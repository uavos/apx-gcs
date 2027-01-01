/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2020, Aliaksei Stratsilatau <sa@uavos.com>
 * All rights reserved
 *
 * This file is part of APX Ground Control.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */
#include "TileLoader.h"
#include "NativeNetwork.h"
#include <App/AppLog.h>
#include <App/AppSecrets.h>
#include <Fact/Fact.h>
#include <QCryptographicHash>
#include <QFileDialog>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QUuid>
#include <QtConcurrent>

#define TILE_DOWNLOAD_TIMEOUT 15000 // [ms] transfer timeout for a tile request

#define TILE_SIZE 256
#define TILE_ZOOM_MIN 2
#define TILE_UP_MAX 6                // zoom levels above a tile its layer may be drawn of: EOX, 14 of 20
#define TILE_UP_FILE 22              // the same for a map in a file, up to zoom 0: nothing is asked of a server
#define TILE_LAYERS_MAX 4            // layers of a map
#define TILE_FETCHED_MAX (32 * 1024) // [KB] layer tiles held in memory

#define TILE_FRESH_DEFAULT (24 * 3600 * 1000LL) // [ms] a tile is fresh where its server says nothing
#define TILE_REFRESH_PAUSE (10 * 60 * 1000)     // [ms] a tile out of date is not fetched anew more often

#define CACHE_LIMIT 5120                  // [MB] tiles kept on disk for a provider
#define CACHE_TRIM_WRITTEN (32 << 20)     // [bytes] a folder is looked over once that much was written
#define CACHE_TRIM_STARTUP 5000           // [ms] after start

#define VIEWPORT_DELAY 1000 // [ms] the copyright of a view is asked once the view rests

#define SESSION_MARGIN 60000 // [ms] a session is asked anew this long before it ends
#define REFUSED_PAUSE 10000  // [ms] a server that refused is not asked again for this long

#define FOLDER_SCAN_DELAY 2000 // [ms] a folder is read once nothing is written there for this long
#define FOLDER_ABSENT_PERIOD 5000 // [ms] a folder that is not there is looked for this often

#define SERVER_ZOOM 19     // deepest zoom of a tile server, where the user says none
#define SERVER_ZOOM_MAX 22

// Esri's servers for applications, a tile is asked with the key: images and static tiles
static const QString ESRI_IMAGES = QStringLiteral(
    "https://ibasemaps-api.arcgis.com/arcgis/rest/services");
static const QString ESRI_STATIC = QStringLiteral(
    "https://static-map-tiles-api.arcgis.com/arcgis/rest/services/static-basemap-tiles-service/v1");
static const QString GOOGLE_API = QStringLiteral("https://tile.googleapis.com");

TileLoader *TileLoader::_instance = nullptr;
TileLoader::TileLoader(Fact *parent)
    : Fact(parent,
           QString(PLUGIN_NAME).toLower(),
           tr("Tile loader"),
           tr("Map tiles loader service"),
           Group,
           "earth")
    , _maps(TileMaps::all())
    , _fetched(TILE_FETCHED_MAX)
{
    _instance = this;

    Q_ASSERT(_maps.size() * TILE_LAYERS_MAX <= 256);

    f_offline = new Fact(this,
                         "offline",
                         tr("Offline mode"),
                         tr("Disable tiles download"),
                         Bool | PersistentValue,
                         "wifi-off");

    // tiles kept on disk are held to the limit, each provider apart
    QTimer::singleShot(CACHE_TRIM_STARTUP, this, &TileLoader::trimCaches);
    // tiles that were to be removed when the application was closed
    if (QFileInfo::exists(removedPath()))
        (void) QtConcurrent::run([path = removedPath()]() { QDir(path).removeRecursively(); });

    // maps in files
    f_pmtiles = new Fact(this,
                         "pmtiles",
                         tr("PMTiles"),
                         tr("Maps in files, shown with no connection"),
                         Group,
                         "file-multiple");
    f_pmtiles_add = new Fact(f_pmtiles,
                             "add",
                             tr("Add file"),
                             tr("Add a map from a PMTiles file to the providers"),
                             Action | Apply,
                             "plus");
    connect(f_pmtiles_add, &Fact::triggered, this, &TileLoader::pickFile);

    f_pmtiles_files = new Fact(f_pmtiles, "files", "", "", Text | PersistentValue);
    f_pmtiles_files->setVisible(false);
    // Not from within the signal, here and for the lists below: a value is read as the loader
    // is put in the tree, while the facts of the menu are gone through, and a map adds its own
    connect(f_pmtiles_files, &Fact::valueChanged, this, &TileLoader::syncFiles, Qt::QueuedConnection);

    f_pmtiles_folder = new Fact(f_pmtiles,
                                "folder",
                                tr("Add folder"),
                                tr("Add a map of every PMTiles file of a folder to the providers"),
                                Action | Apply,
                                "folder-plus");
    connect(f_pmtiles_folder, &Fact::triggered, this, &TileLoader::pickFolder);

    f_pmtiles_folders = new Fact(f_pmtiles, "folders", "", "", Text | PersistentValue);
    f_pmtiles_folders->setVisible(false);
    connect(f_pmtiles_folders, &Fact::valueChanged, this, &TileLoader::syncFolders, Qt::QueuedConnection);

    // files put to a folder and taken from it are maps added and removed
    _scanTimer.setSingleShot(true);
    _scanTimer.setInterval(FOLDER_SCAN_DELAY);
    connect(&_scanTimer, &QTimer::timeout, this, &TileLoader::scanFolders);
    // a folder that is not there tells nothing when it comes: looked for now and then
    _absentTimer.setInterval(FOLDER_ABSENT_PERIOD);
    connect(&_absentTimer, &QTimer::timeout, this, [this]() {
        for (auto it = _folders.constBegin(); it != _folders.constEnd(); ++it) {
            if (!_watcher.directories().contains(it.key()) && QFileInfo::exists(it.key())) {
                scanFolders();
                return;
            }
        }
    });
    connect(&_watcher, &QFileSystemWatcher::directoryChanged, &_scanTimer, qOverload<>(&QTimer::start));
    connect(&_watcher, &QFileSystemWatcher::fileChanged, &_scanTimer, qOverload<>(&QTimer::start));

    // maps of tile servers the user gives the address of
    f_servers = new Fact(this,
                         "servers",
                         tr("Tile servers"),
                         tr("Maps of tile servers given by address"),
                         Group,
                         "server-network");
    f_servers_add = new Fact(f_servers,
                             "add",
                             tr("Add server"),
                             tr("Add a map of a tile server to the providers"),
                             Group,
                             "plus");
    f_servers_name = new Fact(f_servers_add,
                              "sname",
                              tr("Name"),
                              tr("Name of the map in the providers"),
                              Text,
                              "rename-box");
    _serverForm = serverFields(f_servers_add);
    auto f_servers_apply = new Fact(f_servers_add,
                                    "apply",
                                    tr("Add"),
                                    "",
                                    Action | Apply | ShowDisabled);
    f_servers_apply->setEnabled(false);
    const auto filled = [this, f_servers_apply]() {
        f_servers_apply->setEnabled(!f_servers_name->text().trimmed().isEmpty()
                                    && !_serverForm.address->text().trimmed().isEmpty());
    };
    connect(f_servers_name, &Fact::textChanged, this, filled);
    connect(_serverForm.address, &Fact::textChanged, this, filled);
    connect(f_servers_apply, &Fact::triggered, this, &TileLoader::addServer);

    f_servers_list = new Fact(f_servers, "list", "", "", Text | PersistentValue);
    f_servers_list->setVisible(false);
    connect(f_servers_list, &Fact::valueChanged, this, &TileLoader::syncServers, Qt::QueuedConnection);

    // Offline mode, the maps in files and the tile servers are shown with the map view
    // settings, see MapPrefs.
    // The menu of the loader is listed in the tools for the entries of other plugins only:
    // their items and their actions, which are kept apart from the items
    const auto entries = [this]() { return size() + static_cast<int>(actions().size()); };
    const auto listed = [this, entries, own = entries()]() { setVisible(entries() > own); };
    connect(this, &Fact::itemInserted, this, listed);
    connect(this, &Fact::itemRemoved, this, listed);
    connect(this, &Fact::actionsUpdated, this, listed);
    listed();

    // another map has credits and a notice of its own
    connect(this, &TileLoader::mapChanged, this, &TileLoader::mapInfoChanged);

    // tiles not drawn while offline are asked when online again
    connect(f_offline, &Fact::valueChanged, this, [this]() {
        if (f_offline->value().toBool())
            return;
        emit tilesChanged();
        _viewportTimer.start(); // and the copyright of the view
    });

    net = createNativeNetwork(this);

    // providers ask an application to say who it is
    userAgent = QString("APX-GCS/%1").arg(QCoreApplication::applicationVersion()).toUtf8();

    connect(this, &TileLoader::requestCountChanged, this, &TileLoader::updateStatus);

    _viewportTimer.setSingleShot(true);
    _viewportTimer.setInterval(VIEWPORT_DELAY);
    connect(&_viewportTimer, &QTimer::timeout, this, &TileLoader::viewportRequest);

    // keys of the providers are secrets of the application: given in the map settings,
    // read from the keychain of the system when a map that asks one is chosen
    auto secrets = AppSecrets::instance();
    connect(secrets, &AppSecrets::changed, this, &TileLoader::secretChanged);
    for (const auto &key : TileMaps::keys()) {
        secrets->declare(key.secret(), key.title, key.descr);
        secretChanged(key.secret());
    }
    loadKey();
}
TileLoader::~TileLoader()
{
    _instance = nullptr;
    abort();
}

void TileLoader::updateStatus()
{
    int cnt = requestCount();
    setValue(cnt > 0 ? QString::number(cnt) : "");
    setProgress(cnt > 0 ? 0 : -1);
}

// map settings

void TileLoader::setMap(QString provider, QString type)
{
    provider = provider.trimmed().toLower();
    type = type.trimmed().toLower();

    // names of before, "default" and "hybrid map", are resolved to what there is
    const auto providers = mapProviders();
    if (!providers.contains(provider))
        provider = providers.first();

    int m = TileMaps::find(_maps, provider, type);
    if (m < 0) {
        for (int i = 0; i < _maps.size(); ++i) {
            const auto &tmap = _maps.at(i);
            if (tmap.hidden || tmap.provider != provider)
                continue;
            if (m < 0)
                m = i; // the first of the provider
            if (!type.contains(tmap.type))
                continue;
            m = i;
            break;
        }
    }
    if (m < 0 || m == _map)
        return;

    _map = m;
    loadKey();
    emit mapChanged();

    // the copyright of the view is of the map chosen
    _viewportTimer.start();
}

bool TileLoader::addProvider(QObject *source, QString provider, QVariantList maps)
{
    provider = provider.trimmed().toLower();
    if (!source || provider.isEmpty() || maps.isEmpty())
        return false;
    if (mapProviders().contains(provider)) {
        apxConsoleW() << tr("Map provider exists already").append(':') << provider;
        return false;
    }
    if ((_maps.size() + maps.size()) * TILE_LAYERS_MAX > 256)
        return false;

    // its answers: a plugin that has no such signals gives no tiles
    if (!connect(source,
                 SIGNAL(tileLoaded(quint64, QByteArray)),
                 this,
                 SLOT(externalLoaded(quint64, QByteArray)))
        || !connect(source,
                    SIGNAL(tileError(quint64, QString)),
                    this,
                    SLOT(externalError(quint64, QString)))
        || source->metaObject()->indexOfMethod("requestTile(quint64,QString,int,int,int)") < 0) {
        disconnect(source, nullptr, this, nullptr);
        apxConsoleW() << tr("Map provider gives no tiles").append(':') << provider;
        return false;
    }

    for (const auto &i : std::as_const(maps)) {
        const auto v = i.toMap();
        TileMap tmap;
        tmap.provider = provider;
        tmap.type = v.value("type").toString().trimmed().toLower();
        if (tmap.type.isEmpty() || TileMaps::find(_maps, provider, tmap.type) >= 0)
            continue;
        tmap.title = v.value("title", tmap.type).toString();
        tmap.kind = TileMap::External;
        tmap.attribution = v.value("attribution").toString();
        tmap.maxZoom = v.value("maxZoom", 20).toInt();
        tmap.keep = TileKeep::Cache; // kept as the maps of the loader are
        tmap.night = false;
        tmap.owner = source;
        _maps.append(tmap);
    }
    // a plugin that goes away takes its maps with it
    connect(source, &QObject::destroyed, this, [this, provider]() { providerGone(provider); });

    apxConsole() << tr("Map provider added").append(':') << provider;
    emit mapsChanged();
    return true;
}

void TileLoader::providerGone(const QString &provider)
{
    const auto reason = tr("Map provider plugin is not loaded").append(": ") + provider;
    bool current = false;
    for (int i = 0; i < _maps.size(); ++i) {
        auto &tmap = _maps[i];
        if (tmap.kind != TileMap::External || tmap.hidden || tmap.provider != provider)
            continue;

        // listed no more: another may be added under the name
        tmap.hidden = true;
        _down.remove(i);
        current |= i == _map;

        // tiles asked of it are answered by nobody
        const auto keys = _flights.keys();
        for (auto key : keys) {
            if (layerMap(key) == i)
                failFlight(key, reason);
        }
    }
    if (current) {
        // the first map there is
        _map = 0;
        loadKey();
        emit mapChanged();
    }
    emit mapsChanged();
}

void TileLoader::setVisibleArea(double latN, double lonW, double latS, double lonE, int zoom)
{
    _viewN = latN;
    _viewW = lonW;
    _viewS = latS;
    _viewE = lonE;
    _viewZoom = zoom;
    _viewportTimer.start();

    emit visibleAreaChanged(latN, lonW, latS, lonE, zoom);
}

QString TileLoader::mapAttribution() const
{
    // Google: its name, and the copyright of the data in view
    QString text = map().attribution;
    if (_viewportMap == _map && !_viewportCopyright.isEmpty()) {
        if (!text.isEmpty())
            text += QStringLiteral(" · ");
        text += _viewportCopyright.toHtmlEscaped();
    }
    return text;
}

// Google Map Tiles API viewport: the copyright of the data in view

void TileLoader::viewportRequest()
{
    const auto &tmap = map();
    if (tmap.kind != TileMap::Google || _viewZoom <= 0 || f_offline->value().toBool())
        return;

    const auto key = _keys.value(tmap.key);
    if (key.isEmpty())
        return;

    // with the session of the map. Tiles shown from disk ask for none: one is asked here then,
    // once, and not of a server that has just refused. Asked again when the session is given
    const auto session = _sessions.value(_map);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (session.token.isEmpty() || session.ends - SESSION_MARGIN <= now) {
        if (!session.asking && now >= session.refusedUntil)
            sessionBegin(_map);
        return;
    }

    QUrlQuery query;
    query.addQueryItem("session", session.token);
    query.addQueryItem("key", QString::fromLatin1(QUrl::toPercentEncoding(key)));
    query.addQueryItem("zoom", QString::number(_viewZoom));
    query.addQueryItem("north", QString::number(_viewN, 'f', 6));
    query.addQueryItem("south", QString::number(_viewS, 'f', 6));
    query.addQueryItem("east", QString::number(_viewE, 'f', 6));
    query.addQueryItem("west", QString::number(_viewW, 'f', 6));
    QUrl url(GOOGLE_API + "/tile/v1/viewport");
    url.setQuery(query);

    if (_viewportReply) {
        _viewportReply->disconnect(this);
        _viewportReply->abort();
        _viewportReply->deleteLater();
    }
    QNetworkRequest request{url};
    prepare(&request);
    _viewportReply = net->get(request);
    _viewportReply->setProperty("map", _map);
    connect(_viewportReply, &QNetworkReply::finished, this, &TileLoader::viewportReply);
}

void TileLoader::viewportReply()
{
    auto reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();
    if (reply != _viewportReply)
        return;
    _viewportReply = nullptr;

    // one not answered leaves the credit as it is
    if (reply->error() != QNetworkReply::NoError)
        return;

    const int m = reply->property("map").toInt();
    const auto copyright = QJsonDocument::fromJson(reply->readAll()).object().value("copyright").toString();
    if (m == _viewportMap && copyright == _viewportCopyright)
        return;
    _viewportMap = m;
    _viewportCopyright = copyright;
    if (m == _map)
        emit mapInfoChanged(); // the same map and tiles: its credits only
}

// maps in PMTiles files

QStringList TileLoader::listPaths(Fact *list, QHash<QString, QString> *names)
{
    QStringList paths;
    const auto items = QJsonDocument::fromJson(list->value().toString().toUtf8()).array();
    for (const auto &i : items) {
        // a path with the provider name it was given, or a path alone
        const auto path = i.isObject() ? i.toObject().value("path").toString() : i.toString();
        if (path.isEmpty() || paths.contains(path))
            continue;
        paths.append(path);
        const auto name = i.toObject().value("name").toString();
        if (!name.isEmpty() && !names->contains(path))
            names->insert(path, name);
    }
    return paths;
}

QString TileLoader::listValue(const QStringList &paths, const QHash<QString, QString> &names)
{
    if (paths.isEmpty())
        return {};
    QJsonArray list;
    for (const auto &path : paths) {
        QJsonObject file;
        file.insert("path", path);
        file.insert("name", names.value(path));
        list.append(file);
    }
    return QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact));
}

QStringList TileLoader::filePaths()
{
    return listPaths(f_pmtiles_files, &_fileNames);
}

QString TileLoader::filesValue(const QStringList &paths) const
{
    return listValue(paths, _fileNames);
}

void TileLoader::setFilePaths(const QStringList &paths)
{
    // names of the files listed no more are free again
    for (auto it = _fileNames.begin(); it != _fileNames.end();)
        it = paths.contains(it.key()) ? ++it : _fileNames.erase(it);

    f_pmtiles_files->setValue(filesValue(paths));
    syncFiles();
}

void TileLoader::pickFile()
{
    QSettings settings;
    const auto key = QStringLiteral("PMTilesPath");
    QDir dir(settings.value(key, QDir::homePath()).toString());
    if (!dir.exists())
        dir = QDir::home();

    QFileDialog dlg(nullptr, f_pmtiles_add->descr(), dir.canonicalPath());
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setFileMode(QFileDialog::ExistingFiles);
    dlg.setViewMode(QFileDialog::Detail);
    dlg.setNameFilters({tr("PMTiles maps") + " (*.pmtiles)", tr("Any files") + " (*)"});
    if (!dlg.exec() || dlg.selectedFiles().isEmpty())
        return;
    settings.setValue(key, QFileInfo(dlg.selectedFiles().first()).absolutePath());

    auto paths = filePaths();
    for (const auto &file : dlg.selectedFiles()) {
        const auto path = QFileInfo(file).absoluteFilePath();
        if (_filePaths.contains(path)) {
            apxMsgW() << tr("Map file is added already").append(':') << QFileInfo(path).fileName();
            continue;
        }
        // one that is no map is not kept with the settings
        if (addFile(path))
            paths.append(path);
    }
    setFilePaths(paths);
}

void TileLoader::syncFiles()
{
    // the files of the settings are the maps there are
    const auto paths = filePaths();
    for (const auto &path : paths) {
        if (_fileFacts.contains(path))
            continue;
        // one not there now stays in the settings, a drive not connected: listed, to be removed
        if (!addFile(path))
            addFileFact(path, QFileInfo(path).fileName(), tr("not loaded"));
    }
    const auto listed = _fileFacts.keys();
    for (const auto &path : listed) {
        if (!paths.contains(path))
            removeFile(path);
    }

    // the names given now are kept with the paths
    const auto value = filesValue(paths);
    if (value != f_pmtiles_files->value().toString())
        f_pmtiles_files->setValue(value);
}

void TileLoader::addFileFact(const QString &path, const QString &title, const QString &status)
{
    static int count = 0; // names are never used twice
    auto f = new Fact(f_pmtiles, QString("map%1").arg(++count), title, path, Group, "map");
    f->setValue(status);
    auto f_remove = new Fact(f,
                             "remove",
                             tr("Remove"),
                             tr("Remove the map from the providers, the file stays"),
                             Action | Remove,
                             "delete");
    connect(f_remove, &Fact::triggered, this, [this, path]() {
        // not from within the signal of the entry that is removed
        QTimer::singleShot(0, this, [this, path]() {
            auto paths = filePaths();
            paths.removeAll(path);
            setFilePaths(paths);
        });
    });
    _fileFacts.insert(path, f);
}

int TileLoader::addMap(const TileMap &tmap, const QList<QSharedPointer<PMTiles>> &archives)
{
    int m = -1;
    const bool place = (_maps.size() + 1) * TILE_LAYERS_MAX <= 256;
    if (place) {
        m = _maps.size();
        _maps.append(tmap);
    } else {
        for (int i = 0; i < _maps.size() && m < 0; ++i) {
            if (_maps.at(i).hidden)
                m = i;
        }
        if (m < 0)
            return m;
        _maps[m] = tmap;
        _versions.remove(m);
        _down.remove(m);
        _sessions.remove(m);
    }
    if (!archives.isEmpty())
        _files.insert(m, archives);
    // the place of a map taken away: what was asked and held of that one is dropped
    if (!place)
        reset();
    return m;
}

void TileLoader::dropMap(int map)
{
    _files.remove(map);
    _maps[map].hidden = true; // the index stays: the tiles of other maps are told by theirs
    _down.remove(map);

    // tiles asked of it are answered no more
    const auto reason = tr("Map is removed").append(": ") + _maps.at(map).provider;
    const auto keys = _flights.keys();
    for (auto key : keys) {
        if (layerMap(key) == map)
            failFlight(key, reason);
    }

    if (map == _map) {
        // the first map there is
        _map = 0;
        loadKey();
        emit mapChanged();
    }
}

bool TileLoader::providerTaken(const QString &name) const
{
    return mapProviders().contains(name) || _fileNames.values().contains(name)
           || _folderNames.values().contains(name);
}

QString TileLoader::freeProvider(const QString &text, const QString &fallback) const
{
    QString base = TileMaps::name(text);
    if (base.isEmpty())
        base = fallback;
    QString provider = base;
    for (int n = 2; providerTaken(provider); ++n)
        provider = QString("%1-%2").arg(base).arg(n);
    return provider;
}

QSharedPointer<PMTiles> TileLoader::openFile(const QString &path, QString *status)
{
    const QFileInfo info(path);
    const auto refused = [&info, status](const QString &reason) {
        apxMsgW() << tr("Map file").append(':') << info.fileName() << reason;
        *status = reason;
        return QSharedPointer<PMTiles>();
    };

    QSharedPointer<PMTiles> archive(new PMTiles(path));
    if (!archive->open())
        return refused(archive->error());
    if (!archive->raster()) {
        return refused(tr("vector tiles are not supported")
                       + QString(" (%1)").arg(archive->tileTypeName()));
    }
    if (archive->tileType() == PMTiles::Webp || archive->tileType() == PMTiles::Avif) {
        // read as the image formats installed allow
        if (!QImageReader::supportedImageFormats().contains(archive->tileTypeName().toLatin1())) {
            return refused(tr("image format is not supported")
                           + QString(" (%1)").arg(archive->tileTypeName()));
        }
    }

    *status = QString("z%1-%2 %3").arg(archive->minZoom()).arg(archive->maxZoom()).arg(archive->tileTypeName());
    return archive;
}

bool TileLoader::addFile(const QString &path)
{
    const QFileInfo info(path);
    QString status;
    const auto archive = openFile(path, &status);
    if (!archive)
        return false;

    // a provider of its own: the name it was given before, or one made of the file name
    QString provider = _fileNames.value(path);
    if (provider.isEmpty() || mapProviders().contains(provider))
        provider = freeProvider(info.completeBaseName(), "pmtiles");

    TileMap tmap;
    tmap.provider = provider;
    tmap.type = "map";
    tmap.title = archive->name().isEmpty() ? info.fileName() : archive->name();
    tmap.kind = TileMap::File;
    tmap.source = path;
    tmap.attribution = archive->attribution();
    tmap.maxZoom = archive->maxZoom();
    tmap.minZoom = archive->minZoom();
    tmap.keep = TileKeep::None; // the file is the tiles kept
    tmap.night = false;

    const int m = addMap(tmap, {archive});
    if (m < 0) {
        apxMsgW() << tr("Map file").append(':') << info.fileName() << tr("there is no place for more maps");
        return false;
    }

    _fileNames.insert(path, provider);
    _filePaths.insert(path, m);
    addFileFact(path, provider, status);

    apxMsg() << tr("Map provider added").append(':') << provider;
    emit mapsChanged();
    return true;
}

void TileLoader::removeFile(const QString &path)
{
    if (auto f = _fileFacts.take(path))
        f->deleteFact();

    // listed, though never loaded
    if (!_filePaths.contains(path))
        return;

    dropMap(_filePaths.take(path));
    emit mapsChanged();
}

// folders of PMTiles files

QStringList TileLoader::folderPaths()
{
    return listPaths(f_pmtiles_folders, &_folderNames);
}

void TileLoader::setFolderPaths(const QStringList &paths)
{
    // names of the folders listed no more are free again
    for (auto it = _folderNames.begin(); it != _folderNames.end();)
        it = paths.contains(it.key()) ? ++it : _folderNames.erase(it);

    f_pmtiles_folders->setValue(listValue(paths, _folderNames));
    syncFolders();
}

void TileLoader::pickFolder()
{
    QSettings settings;
    const auto key = QStringLiteral("PMTilesPath");
    QDir dir(settings.value(key, QDir::homePath()).toString());
    if (!dir.exists())
        dir = QDir::home();

    const auto picked = QFileDialog::getExistingDirectory(nullptr,
                                                          f_pmtiles_folder->descr(),
                                                          dir.canonicalPath());
    if (picked.isEmpty())
        return;
    const auto path = QDir(picked).absolutePath();
    settings.setValue(key, path);

    auto paths = folderPaths();
    if (paths.contains(path)) {
        apxMsgW() << tr("Map folder is added already").append(':') << QDir(path).dirName();
        return;
    }
    paths.append(path);
    setFolderPaths(paths);
}

void TileLoader::syncFolders()
{
    // the folders of the settings are the providers there are
    const auto paths = folderPaths();
    for (const auto &path : paths) {
        if (_folders.contains(path))
            continue;

        // the name the folder was given before, or one made of its name
        Folder folder;
        folder.provider = _folderNames.value(path);
        if (folder.provider.isEmpty() || mapProviders().contains(folder.provider))
            folder.provider = freeProvider(QDir(path).dirName(), "folder");
        _folderNames.insert(path, folder.provider);

        // entry in the menu: the files of the folder, with its removal
        static int count = 0; // names are never used twice
        folder.fact = new Fact(f_pmtiles, QString("folder%1").arg(++count), folder.provider, path, Group, "folder");
        auto f_remove = new Fact(folder.fact,
                                 "remove",
                                 tr("Remove"),
                                 tr("Remove the map from the providers, the folder stays"),
                                 Action | Remove,
                                 "delete");
        connect(f_remove, &Fact::triggered, this, [this, path]() {
            // not from within the signal of the entry that is removed
            QTimer::singleShot(0, this, [this, path]() {
                auto paths = folderPaths();
                paths.removeAll(path);
                setFolderPaths(paths);
            });
        });
        // looked over as its entry is opened: a drive may tell nothing of its files
        connect(folder.fact, &Fact::triggered, this, [this, path]() {
            QTimer::singleShot(0, this, [this, path]() {
                if (scanFolder(path))
                    emit mapsChanged();
            });
        });
        _folders.insert(path, folder);

        // one not there now stays in the settings, a drive not connected: listed, to be removed
        if (scanFolder(path)) {
            apxMsg() << tr("Map provider added").append(':') << folder.provider;
            emit mapsChanged();
        }
    }

    const auto listed = _folders.keys();
    for (const auto &path : listed) {
        if (paths.contains(path))
            continue;
        const auto folder = _folders.take(path);
        _watcher.removePath(path);
        for (auto it = folder.files.constBegin(); it != folder.files.constEnd(); ++it)
            _watcher.removePath(it.key());
        if (folder.map >= 0)
            dropMap(folder.map);
        folder.fact->deleteFact();
        emit mapsChanged();
    }

    watchAbsent();

    // the names given now are kept with the paths
    const auto value = listValue(paths, _folderNames);
    if (value != f_pmtiles_folders->value().toString())
        f_pmtiles_folders->setValue(value);
}

void TileLoader::watchAbsent()
{
    bool absent = false;
    for (auto it = _folders.constBegin(); it != _folders.constEnd() && !absent; ++it)
        absent = !_watcher.directories().contains(it.key());
    if (absent && !_absentTimer.isActive())
        _absentTimer.start();
    else if (!absent)
        _absentTimer.stop();
}

void TileLoader::scanFolders()
{
    bool changed = false;
    const auto paths = _folders.keys();
    for (const auto &path : paths)
        changed |= scanFolder(path);
    if (changed)
        emit mapsChanged();
}

bool TileLoader::scanFolder(const QString &path)
{
    const auto it = _folders.find(path);
    if (it == _folders.end())
        return false;
    auto &folder = *it;

    // A folder that was not there is watched once it is: a drive connected. One that is gone
    // is watched no more, and looked for until it is back
    const QDir dir(path);
    const bool watched = _watcher.directories().contains(path);
    if (dir.exists() && !watched)
        _watcher.addPath(path);
    else if (!dir.exists() && watched)
        _watcher.removePath(path);
    watchAbsent();

    QFileInfoList list;
    if (dir.exists())
        list = dir.entryInfoList({"*.pmtiles"}, QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase);

    bool maps = false;                       // the files that are maps are others
    bool entries = folder.fact->size() == 0; // the files listed are others
    QStringList found;
    for (const auto &info : std::as_const(list)) {
        const auto file = info.absoluteFilePath();
        found.append(file);

        // a file written over is told of by the file, not by the folder
        if (!_watcher.files().contains(file))
            _watcher.addPath(file);

        const auto stamp = QString("%1 %2").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
        const auto known = folder.files.constFind(file);
        const bool was = known != folder.files.constEnd() && known->archive;
        if (known != folder.files.constEnd() && known->stamp == stamp)
            continue; // read already, a map or not

        // a file more, or one written anew
        FolderFile entry;
        entry.stamp = stamp;
        entry.archive = openFile(file, &entry.status);
        maps |= was || entry.archive;
        folder.files.insert(file, entry);
        entries = true;
    }

    // files taken from the folder
    for (auto i = folder.files.begin(); i != folder.files.end();) {
        if (found.contains(i.key())) {
            ++i;
            continue;
        }
        maps |= !i->archive.isNull();
        _watcher.removePath(i.key());
        i = folder.files.erase(i);
        entries = true;
    }

    // One map of all the files. Where they overlap the tile is of the first by name;
    // the map is as deep as the deepest of them, the others are shown enlarged past theirs.
    QList<QSharedPointer<PMTiles>> archives;
    int zoom = 0;
    int least = 32; // no tiles of the zooms below in any of them
    QStringList credits;
    for (const auto &file : std::as_const(found)) {
        const auto archive = folder.files.value(file).archive;
        if (!archive)
            continue;
        archives.append(archive);
        zoom = qMax(zoom, archive->maxZoom());
        least = qMin(least, archive->minZoom());
        if (!archive->attribution().isEmpty() && !credits.contains(archive->attribution()))
            credits.append(archive->attribution());
    }

    if (entries) {
        // the files as they are read: what each one is, or why it is no map
        folder.fact->deleteChildren();
        for (const auto &file : std::as_const(found)) {
            const auto entry = folder.files.value(file);
            static int names = 0; // never used twice
            auto f = new Fact(folder.fact,
                              QString("file%1").arg(++names),
                              QFileInfo(file).fileName(),
                              file,
                              NoFlags,
                              entry.archive ? "map" : "alert-circle-outline");
            f->setValue(entry.status);
        }
        folder.fact->setValue(dir.exists() ? QString::number(archives.size()) : tr("not found"));
    }
    // the same files, and no map of them yet: there was no place for it, there may be now
    if (!maps && (folder.map >= 0 || archives.isEmpty()))
        return false;

    if (archives.isEmpty()) {
        // no file of it is a map now
        if (folder.map < 0)
            return false;
        dropMap(folder.map);
        folder.map = -1;
        return true;
    }

    if (folder.map >= 0) {
        // the same map, of other files: what was read of those before is dropped
        _files.insert(folder.map, archives);
        _maps[folder.map].maxZoom = zoom;
        _maps[folder.map].minZoom = least;
        _maps[folder.map].attribution = credits.join(", ");
        reset();
        if (folder.map == _map)
            emit mapChanged();
        return false;
    }

    TileMap tmap;
    tmap.provider = folder.provider;
    tmap.type = "map";
    tmap.title = dir.dirName();
    tmap.kind = TileMap::File;
    tmap.source = path;
    tmap.attribution = credits.join(", ");
    tmap.maxZoom = zoom;
    tmap.minZoom = least;
    tmap.keep = TileKeep::None; // the files are the tiles kept
    tmap.night = false;

    folder.map = addMap(tmap, archives);
    if (folder.map < 0) {
        apxMsgW() << tr("Map folder").append(':') << folder.provider << tr("there is no place for more maps");
        return false;
    }
    return true;
}

// tile servers of the user

TileLoader::ServerFields TileLoader::serverFields(Fact *parent)
{
    ServerFields fields;
    fields.address = new Fact(parent,
                              "address",
                              tr("Address"),
                              tr("Address of a tile, with {z}, {x} and {y} where the tile is told"),
                              Text,
                              "link-variant");
    fields.over = new Fact(parent,
                           "over",
                           tr("Names address"),
                           tr("Address of the tiles drawn over the map: names and roads, may be empty"),
                           Text,
                           "layers");
    fields.zoom = new Fact(parent,
                           "zoom",
                           tr("Max zoom"),
                           tr("Deepest zoom the server has, the map is shown enlarged past it"),
                           Int,
                           "magnify-plus-outline");
    fields.zoom->setMin(1);
    fields.zoom->setMax(SERVER_ZOOM_MAX);
    fields.zoom->setValue(SERVER_ZOOM);
    fields.credit = new Fact(parent,
                             "credit",
                             tr("Credit"),
                             tr("Credit of the map, shown on it"),
                             Text,
                             "copyright");
    return fields;
}

TileLoader::Server TileLoader::serverOf(const QString &name, const ServerFields &fields)
{
    Server server;
    server.name = name;
    server.address = TileMaps::addressOf(fields.address->text());
    server.over = TileMaps::addressOf(fields.over->text());
    server.zoom = qBound(1, fields.zoom->value().toInt(), SERVER_ZOOM_MAX);
    server.credit = fields.credit->text().trimmed();
    return server;
}

void TileLoader::showServer(const Server &server, const ServerFields &fields)
{
    _serverShown = true;
    fields.address->setValue(server.address);
    fields.over->setValue(server.over);
    fields.zoom->setValue(server.zoom);
    fields.credit->setValue(server.credit);
    _serverShown = false;
}

QString TileLoader::serverError(const Server &server)
{
    if (server.name.isEmpty())
        return tr("name is not set");
    const auto error = TileMaps::addressError(server.address);
    if (!error.isEmpty() || server.over.isEmpty())
        return error;
    return TileMaps::addressError(server.over);
}

QList<TileLoader::Server> TileLoader::servers() const
{
    QList<Server> list;
    QStringList names;
    const auto items = QJsonDocument::fromJson(f_servers_list->value().toString().toUtf8()).array();
    for (const auto &i : items) {
        const auto v = i.toObject();
        Server server;
        server.name = TileMaps::name(v.value("name").toString());
        if (server.name.isEmpty() || names.contains(server.name))
            continue;
        names.append(server.name);
        server.address = v.value("address").toString();
        server.over = v.value("over").toString();
        server.zoom = qBound(1, v.value("zoom").toInt(SERVER_ZOOM), SERVER_ZOOM_MAX);
        server.credit = v.value("credit").toString();
        list.append(server);
    }
    return list;
}

void TileLoader::setServers(const QList<Server> &list)
{
    QJsonArray items;
    for (const auto &server : list) {
        QJsonObject v;
        v.insert("name", server.name);
        v.insert("address", server.address);
        v.insert("over", server.over);
        v.insert("zoom", server.zoom);
        v.insert("credit", server.credit);
        items.append(v);
    }
    f_servers_list->setValue(
        items.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(items).toJson(QJsonDocument::Compact)));
    syncServers();
}

bool TileLoader::serverMap(const Server &server, TileMap *tmap) const
{
    if (!serverError(server).isEmpty())
        return false;

    tmap->provider = server.name;
    tmap->type = "map";
    tmap->title = server.name;
    tmap->kind = TileMap::Address;
    tmap->source = server.address;
    tmap->over = server.over.isEmpty() ? QStringList() : QStringList{server.over};
    tmap->attribution = server.credit.toHtmlEscaped();
    tmap->maxZoom = server.zoom;
    tmap->night = false;

    // files and a server of this computer are asked in Offline mode too, and are not kept
    // once more; the tiles of any other server are kept as those of the loader's own maps
    tmap->local = TileMaps::addressLocal(server.address)
                  && (server.over.isEmpty() || TileMaps::addressLocal(server.over));
    tmap->keep = tmap->local ? TileKeep::None : TileKeep::Cache;

    // kept apart for every address and zoom: tiles of another are never shown for these
    const auto what = server.address + '\n' + server.over + '\n' + QString::number(server.zoom);
    tmap->folder = QString::fromLatin1(
        QCryptographicHash::hash(what.toUtf8(), QCryptographicHash::Sha1).toHex().left(12));
    return true;
}

void TileLoader::syncServers()
{
    // the servers of the settings are the providers there are
    bool changed = false;
    QStringList names;
    const auto list = servers();
    for (const auto &server : list) {
        TileMap tmap;
        if (!serverMap(server, &tmap))
            continue;

        const auto known = _serverMaps.constFind(server.name);
        if (known == _serverMaps.constEnd()) {
            if (providerTaken(server.name)) {
                apxConsoleW() << tr("Map provider exists already").append(':') << server.name;
                continue;
            }
            const int m = addMap(tmap);
            if (m < 0) {
                apxMsgW() << tr("Tile server").append(':') << server.name
                          << tr("there is no place for more maps");
                continue;
            }
            names.append(server.name);
            _serverMaps.insert(server.name, m);
            addServerFact(server);
            apxMsg() << tr("Map provider added").append(':') << server.name;
            changed = true;
            continue;
        }
        names.append(server.name);

        const int m = known.value();
        auto &now = _maps[m];
        if (now.folder == tmap.folder && now.attribution == tmap.attribution)
            continue;

        // edited. Tiles of another address or zoom: those asked and those kept are dropped
        QString kept;
        const bool tiles = now.folder != tmap.folder;
        if (tiles && now.keeps())
            kept = mapPath(m);
        now = tmap;
        if (tiles) {
            _versions.remove(m);
            _down.remove(m);
            reset();
        }
        if (!kept.isEmpty())
            removeKept(kept);
        if (m == _map)
            emit mapChanged();
        changed = true;
    }

    // servers listed no more
    const auto listed = _serverMaps.keys();
    for (const auto &name : listed) {
        if (names.contains(name))
            continue;
        const int m = _serverMaps.take(name);
        const QString kept = _maps.at(m).keeps() ? mapPath(m) : QString();
        dropMap(m);
        if (!kept.isEmpty())
            removeKept(kept);
        _serverFields.remove(name);
        if (auto f = _serverFacts.take(name))
            f->deleteFact();
        changed = true;
    }

    if (changed)
        emit mapsChanged();
}

void TileLoader::addServerFact(const Server &server)
{
    const auto name = server.name;
    static int count = 0; // names are never used twice
    auto f = new Fact(f_servers, QString("server%1").arg(++count), name, "", Group, "server");

    const auto fields = serverFields(f);
    showServer(server, fields);
    for (auto field : {fields.address, fields.over, fields.zoom, fields.credit})
        connect(field, &Fact::valueChanged, this, [this, name]() { serverEdited(name); });

    auto f_remove = new Fact(f,
                             "remove",
                             tr("Remove"),
                             tr("Remove the map from the providers"),
                             Action | Remove,
                             "delete");
    connect(f_remove, &Fact::triggered, this, [this, name]() {
        // not from within the signal of the entry that is removed
        QTimer::singleShot(0, this, [this, name]() {
            auto list = servers();
            list.removeIf([&name](const Server &server) { return server.name == name; });
            setServers(list);
        });
    });

    _serverFacts.insert(name, f);
    _serverFields.insert(name, fields);
}

void TileLoader::serverEdited(const QString &name)
{
    if (_serverShown || !_serverFields.contains(name))
        return;
    const auto fields = _serverFields.value(name);

    auto list = servers();
    for (auto &server : list) {
        if (server.name != name)
            continue;
        const auto edited = serverOf(name, fields);
        if (edited == server)
            return;
        const auto error = serverError(edited);
        if (!error.isEmpty()) {
            // as it was
            apxMsgW() << tr("Tile server").append(':') << name << error;
            showServer(server, fields);
            return;
        }
        server = edited;
        setServers(list);
        // the address as it is asked
        showServer(edited, fields);
        return;
    }
}

void TileLoader::addServer()
{
    const auto server = serverOf(TileMaps::name(f_servers_name->text()), _serverForm);
    auto error = serverError(server);
    if (error.isEmpty() && providerTaken(server.name))
        error = tr("Map provider exists already").append(": ") + server.name;
    if (!error.isEmpty()) {
        apxMsgW() << tr("Tile server").append(':') << error;
        return;
    }

    auto list = servers();
    list.append(server);
    setServers(list);
    if (!_serverMaps.contains(server.name)) {
        // no place for it
        list.removeLast();
        setServers(list);
        return;
    }

    // the form is empty for the next one
    f_servers_name->setValue(QString());
    Server empty;
    empty.zoom = SERVER_ZOOM;
    showServer(empty, _serverForm);
}

void TileLoader::removeKept(const QString &path)
{
    // of a server of the user only: maps/<provider>/<folder of the address>
    if (!path.startsWith(cachePath() + '/') || !QFileInfo::exists(path))
        return;
    // Taken out of the way first: the same address may be set again before its tiles of
    // before are all removed, and the tiles kept from then on are in a folder of their own.
    // Where it can not be moved it stays: the tiles in it are of this address
    const QDir bin(removedPath());
    if (!bin.mkpath("."))
        return;
    const auto gone = bin.absoluteFilePath(QUuid::createUuid().toString(QUuid::WithoutBraces));
    if (!QDir().rename(path, gone))
        return;
    // the folder of the provider too, when nothing else is in it
    QDir().rmdir(QFileInfo(path).absolutePath());
    // in a worker, there may be many
    (void) QtConcurrent::run([gone]() { QDir(gone).removeRecursively(); });
}

// tiles kept on disk

void TileLoader::trimCaches()
{
    QStringList providers;
    for (const auto &tmap : std::as_const(_maps)) {
        if (tmap.keeps() && !tmap.hidden && !providers.contains(tmap.provider))
            providers.append(tmap.provider);
    }
    for (const auto &provider : std::as_const(providers))
        trimCache(provider);
}

void TileLoader::trimCache(const QString &provider)
{
    if (_trimming.contains(provider))
        return;
    _trimming.insert(provider);
    _written.remove(provider);

    const QString folder = cachePath() + '/' + provider;
    const qint64 limit = qint64(CACHE_LIMIT) << 20;
    QtConcurrent::run(&TileCache::trim, folder, limit).then(this, [this, provider](TileCache::Result result) {
        _trimming.remove(provider);
        if (result.removed > 0) {
            apxConsole() << tr("Map tiles removed from cache").append(':') << provider << result.removed
                         << QString("(%1 MB)").arg(result.freed >> 20);
        }
    });
}

void TileLoader::loadKey()
{
    // the key of the map drawn, where it asks one
    for (const auto &key : TileMaps::keys()) {
        if (key.name == map().key)
            AppSecrets::instance()->load(key.secret());
    }
}

void TileLoader::secretChanged(QString name)
{
    for (const auto &key : TileMaps::keys()) {
        if (key.secret() != name)
            continue;
        setKey(key.name, AppSecrets::instance()->value(name));
        return;
    }
}

void TileLoader::setKey(QString name, QString key)
{
    name = name.trimmed();
    key = key.trimmed();
    if (name.isEmpty() || _keys.value(name) == key)
        return;

    if (key.isEmpty())
        _keys.remove(name);
    else
        _keys.insert(name, key);

    // sessions are of the key before, tiles refused with it are asked anew
    for (int i = 0; i < _maps.size(); ++i) {
        if (_maps.at(i).key != name)
            continue;
        _sessions.remove(i);
        _down.remove(i);
        if (_viewportMap == i)
            _viewportMap = -1; // asked anew with the key
    }
    reset();
    emit mapChanged();

    // the copyright of the view was asked before the key was read
    if (map().key == name)
        _viewportTimer.start();
}

QString TileLoader::mapNotice() const
{
    const QString reason = locked(map());
    if (!reason.isEmpty())
        return reason;
    const QString down = _down.value(_map);
    return down.isEmpty() ? down : tr("Map tiles not loaded").append(": ") + down;
}

QString TileLoader::locked(const TileMap &map) const
{
    if (!map.key.isEmpty() && _keys.value(map.key).isEmpty())
        return tr("API key is not set").append(": ") + map.key;
    if (map.kind == TileMap::External && !map.owner)
        return tr("Map provider plugin is not loaded").append(": ") + map.provider;
    if (map.hidden)
        return tr("Map is removed").append(": ") + map.provider;
    return {};
}

QString TileLoader::mapPath(int map) const
{
    // GoogleHybrid, EsriSatellite: the names the folders always had
    const auto capital = [](QString s) {
        if (!s.isEmpty())
            s[0] = s.at(0).toUpper();
        return s;
    };
    const auto &tmap = _maps.at(map);
    // a server of the user: a folder of its address
    const auto folder = tmap.folder.isEmpty() ? capital(tmap.provider) + capital(tmap.type) : tmap.folder;
    return cachePath() + '/' + tmap.provider + '/' + folder;
}

void TileLoader::sourceDown(int map, const QString &reason, bool refused)
{
    if (_down.value(map) == reason)
        return;
    const bool reported = _down.contains(map);
    _down.insert(map, reason);
    if (refused) {
        // a key refused is the operator's to put right
        apxMsgW() << tr("Map tiles").append(':') << _maps.at(map).id() << reason;
    } else if (!reported) {
        apxConsoleW() << tr("Map tiles not loaded").append(':') << _maps.at(map).id() << reason;
    }
    if (map == _map)
        emit mapInfoChanged();
}

void TileLoader::sourceUp(int map)
{
    if (!_down.remove(map))
        return;
    if (map == _map)
        emit mapInfoChanged(); // the notice
}

// tiles on disk: those looked at are kept and shown from there after, with no connection too

bool TileLoader::readTile(quint64 uid, QByteArray *data, bool *stale)
{
    const int m = type(uid);
    const QString base = mapPath(m);
    const QString name = QString::number(level(uid)) + '/' + basename(uid) + ".jpg";

    const auto versions = mapVersions(m);
    for (const auto &version : versions) {
        const QString path = base + '/' + version + '/' + name;
        if (!QFile::exists(path))
            continue;
        if (!data)
            return true;

        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        *data = file.readAll();
        if (stale) {
            // of a server: fresh until the time kept with the file
            const auto until = file.fileTime(QFileDevice::FileModificationTime);
            *stale = network(_maps.at(m)) && (!until.isValid() || until <= QDateTime::currentDateTime());
        }
        // looked at now: what tells which tiles to keep when the limit is reached
        TileCache::looked(file);
        file.close();
        if (!data->isEmpty())
            return true;
    }
    return false;
}

QStringList TileLoader::mapVersions(int map)
{
    // looked up once a map
    auto versions = _versions.constFind(map);
    if (versions == _versions.constEnd()) {
        auto list = QDir(mapPath(map)).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        std::sort(list.begin(), list.end(), [](const QString &a, const QString &b) {
            return a.toInt() < b.toInt();
        });
        versions = _versions.insert(map, list);
    }
    return *versions;
}

void TileLoader::saveTile(quint64 uid, const QByteArray &data, qint64 fresh)
{
    const int m = type(uid);
    const QString version = QStringLiteral("0");
    QDir dir(mapPath(m) + '/' + version + '/' + QString::number(level(uid)));
    if (!dir.exists())
        dir.mkpath(".");

    QFile file(dir.absoluteFilePath(basename(uid) + ".jpg"));
    if (!file.open(QIODevice::WriteOnly))
        return; // what is kept stays as it is
    {
        file.write(data);
        if (network(_maps.at(m))) {
            // fresh until: kept as the modification time, once everything is written.
            // A time that is past by now is kept as it is, the tile is out of date at once:
            // the default is for a server that said nothing
            if (fresh <= 0)
                fresh = QDateTime::currentMSecsSinceEpoch() + TILE_FRESH_DEFAULT;
            file.flush();
            file.setFileTime(QDateTime::fromMSecsSinceEpoch(fresh), QFileDevice::FileModificationTime);
        }
        file.close();
    }

    // the folder is there from now on
    if (!mapVersions(m).contains(version))
        _versions[m].prepend(version);

    // the tile kept by a version before is replaced by this one, not kept beside it
    const QString name = QString::number(level(uid)) + '/' + basename(uid) + ".jpg";
    const auto versions = mapVersions(m);
    for (const auto &other : versions) {
        if (other != version)
            QFile::remove(mapPath(m) + '/' + other + '/' + name);
    }

    // held to the limit, looked over once in a while
    const auto &provider = _maps.at(m).provider;
    if ((_written[provider] += data.size()) >= CACHE_TRIM_WRITTEN)
        trimCache(provider);
}

// tiles for the map view

void TileLoader::loadTile(quint64 uid)
{
    const int m = type(uid);
    if (m < _maps.size() && _maps.at(m).keeps()) {
        QByteArray data;
        bool stale = false;
        if (readTile(uid, &data, &stale)) {
            emit tileLoaded(uid, data);
            if (stale)
                refresh(uid);
            return;
        }
    }
    if (_jobs.contains(uid) || _composing.contains(uid))
        return;
    request(uid);
}

void TileLoader::refresh(quint64 uid)
{
    // out of date: shown as it is kept, and fetched anew where the server can be asked
    if (_refreshing.contains(uid) || _jobs.contains(uid) || _composing.contains(uid))
        return;
    const auto &tmap = _maps.at(type(uid));
    if (f_offline->value().toBool() || !locked(tmap).isEmpty())
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (_refreshTried.size() > 100000)
        _refreshTried.clear();
    if (now - _refreshTried.value(uid) < TILE_REFRESH_PAUSE)
        return;
    _refreshTried.insert(uid, now);

    _refreshing.insert(uid);
    request(uid);
}

void TileLoader::loadCancel(quint64 uid)
{
    Q_UNUSED(uid)
}

void TileLoader::abort()
{
    auto replies = _replies.keys();
    replies.append(_sessionReplies.keys());
    _replies.clear();
    _sessionReplies.clear();
    for (auto reply : replies) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    for (auto &session : _sessions) {
        session.asking = false;
        session.waiting.clear();
    }
    _flights.clear();
    _refreshing.clear();

    // tiles drawn in a worker are answered here: what they come to after is not given
    _aborts++;
    auto tiles = _jobs.keys();
    tiles.append(_composing.values());
    _jobs.clear();
    _composing.clear();
    if (tiles.isEmpty())
        return;
    emit requestCountChanged();
    const auto reason = tr("Aborted");
    for (auto uid : tiles)
        failed(uid, reason);
}

void TileLoader::reset()
{
    abort();
    _fetched.clear();
    emit tilesChanged();
}

quint64 TileLoader::layerKey(quint64 uid, int layer, int up)
{
    return TileLoader::uid(type(uid) * TILE_LAYERS_MAX + layer,
                           level(uid) - up,
                           x(uid) >> up,
                           y(uid) >> up);
}
int TileLoader::layerMap(quint64 key)
{
    return type(key) / TILE_LAYERS_MAX;
}
int TileLoader::layerIndex(quint64 key)
{
    return type(key) % TILE_LAYERS_MAX;
}

void TileLoader::request(quint64 uid)
{
    if (_jobs.contains(uid) || _composing.contains(uid))
        return;

    const int m = type(uid);
    if (m >= _maps.size()) {
        failed(uid, tr("Unknown map"));
        return;
    }
    const auto &tmap = _maps.at(m);

    // a plugin is asked offline too: it may keep tiles of its own; a file is read as ever
    const bool offline = f_offline->value().toBool() && network(tmap);
    const auto reason = offline ? tr("Offline mode") : locked(tmap);
    if (!reason.isEmpty()) {
        failed(uid, reason);
        return;
    }

    // past the zoom a map has, the deepest there is, enlarged
    const int up = qMax(0, level(uid) - tmap.maxZoom);
    const int layers = tmap.layers();
    if (up > (tmap.kind == TileMap::File ? TILE_UP_FILE : TILE_UP_MAX) || layers > TILE_LAYERS_MAX) {
        failed(uid, tr("No map at this zoom"));
        return;
    }

    Job job;
    for (int i = 0; i < layers; ++i) {
        Layer layer;
        layer.up = up;
        // Esri's static tiles are 512 px: one is the four tiles of the next zoom, a part of it
        // is drawn pixel to pixel and its names are of the size they are meant to be
        if (tmap.kind == TileMap::Esri && esriStatic(i == 0 ? tmap.source : tmap.over.at(i - 1)))
            layer.up = qMax(1, up);
        job.layers.append(layer);
    }
    _jobs.insert(uid, job);
    emit requestCountChanged();

    for (int i = 0; i < layers; ++i)
        ask(uid, i);
}

void TileLoader::ask(quint64 uid, int layer)
{
    const auto job = _jobs.constFind(uid);
    if (job == _jobs.constEnd())
        return; // failed by another layer

    const auto key = layerKey(uid, layer, job->layers.at(layer).up);

    if (const auto held = _fetched.object(key)) {
        // one out of date is asked again
        if (held->fresh == 0 || held->fresh > QDateTime::currentMSecsSinceEpoch()) {
            const Fetched fetched = *held;
            landed(uid, layer, fetched.data, fetched.fresh);
            return;
        }
    }

    // one fetch a layer tile, however many tiles wait for it
    const bool flying = _flights.contains(key);
    auto &waiting = _flights[key];
    if (!waiting.contains(uid))
        waiting.append(uid);
    if (!flying)
        fetch(key);
}

void TileLoader::fetch(quint64 key)
{
    const int m = layerMap(key);
    const int layer = layerIndex(key);
    const auto &tmap = _maps.at(m);

    // Offline mode may be set since the tile was asked: a session given later, a tile of the
    // zoom above. Nothing is asked of a server then; a plugin and a file are asked as ever.
    if (f_offline->value().toBool() && network(tmap)) {
        failFlight(key, tr("Offline mode"));
        return;
    }

    const int z = level(key);
    const quint32 tx = x(key);
    const quint32 ty = y(key);

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!tmap.key.isEmpty()) {
        // a key refused is not tried again for every tile
        const auto &state = _sessions[m];
        if (now < state.refusedUntil) {
            const QString reason = state.refused;
            failFlight(key, reason);
            return;
        }
    }

    QString address;
    switch (tmap.kind) {
    case TileMap::External:
        // the plugin answers with externalLoaded() or externalError(), never from within the call
        QMetaObject::invokeMethod(tmap.owner,
                                  "requestTile",
                                  Qt::QueuedConnection,
                                  Q_ARG(quint64, key),
                                  Q_ARG(QString, tmap.type),
                                  Q_ARG(int, z),
                                  Q_ARG(int, int(tx)),
                                  Q_ARG(int, int(ty)));
        return;

    case TileMap::File: {
        // of the first file that has the tile: a folder is a map of several
        QByteArray data;
        const auto archives = _files.value(m);
        for (const auto &archive : archives) {
            data = readable(archive->tile(z, tx, ty));
            if (!data.isEmpty())
                break;
        }
        layerLoaded(key, data);
    }
        return;

    case TileMap::Address:
        address = TileMaps::address(layer == 0 ? tmap.source : tmap.over.at(layer - 1), z, tx, ty);
        break;

    case TileMap::Esri: {
        // row before column
        const auto source = layer == 0 ? tmap.source : tmap.over.at(layer - 1);
        address = (esriStatic(source) ? ESRI_STATIC + '/' + source + "/static/tile/"
                                      : ESRI_IMAGES + '/' + source + "/MapServer/tile/")
                  + QString::number(z) + '/' + QString::number(ty) + '/' + QString::number(tx)
                  + "?token=" + QString::fromLatin1(QUrl::toPercentEncoding(_keys.value(tmap.key)));
    } break;

    case TileMap::Google: {
        auto &session = _sessions[m];
        if (session.token.isEmpty() || session.ends - SESSION_MARGIN <= now) {
            // asked once, however many tiles wait for it
            session.waiting.append(key);
            if (!session.asking)
                sessionBegin(m);
            return;
        }
        address = GOOGLE_API + "/v1/2dtiles/" + QString::number(z) + '/' + QString::number(tx) + '/'
                  + QString::number(ty) + "?session=" + session.token
                  + "&key=" + QString::fromLatin1(QUrl::toPercentEncoding(_keys.value(tmap.key)));
    } break;
    }

    QNetworkRequest request{QUrl(address)};
    prepare(&request);
    auto reply = net->get(request);
    _replies.insert(reply, key);
    connect(reply, &QNetworkReply::finished, this, &TileLoader::fetched);
}

void TileLoader::prepare(QNetworkRequest *request)
{
    request->setRawHeader("Accept", "*/*");
    request->setRawHeader("User-Agent", userAgent);

    // don't let stalled requests hang forever, spread requests over connections
    request->setTransferTimeout(TILE_DOWNLOAD_TIMEOUT);
    request->setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
}

QString TileLoader::refusal(QNetworkReply *reply, const QByteArray &body)
{
    int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status > 0) {
        // Google and Esri say why in their answer
        const auto error = QJsonDocument::fromJson(body).object().value("error").toObject();
        status = error.value("code").toInt(status);
        auto said = error.value("message").toString();
        if (said.isEmpty())
            said = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
        return QString("%1 %2").arg(status).arg(said).trimmed();
    }
    const auto name = QMetaEnum::fromType<QNetworkReply::NetworkError>().valueToKey(reply->error());
    return name ? QString(name) : tr("Network error");
}

void TileLoader::fetched()
{
    auto reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();

    const auto it = _replies.constFind(reply);
    if (it == _replies.constEnd())
        return;
    const quint64 key = it.value();
    _replies.erase(it);

    const int m = layerMap(key);
    const int layer = layerIndex(key);
    const auto &tmap = _maps.at(m);

    int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QByteArray data = reply->readAll();
    bool error = reply->error() != QNetworkReply::NoError;

    // Esri answers 200 to a key it does not take, the refusal where the picture would be
    if (tmap.kind == TileMap::Esri && !isImage(data)) {
        const auto said = QJsonDocument::fromJson(data).object().value("error").toObject();
        if (!said.isEmpty()) {
            status = said.value("code").toInt(status);
            error = true;
        }
    }

    // none there: past its coverage, or a zoom it has not; a file that is not there
    bool none = status == 404 || status == 204 || reply->error() == QNetworkReply::ContentNotFoundError;

    if (!none && error) {
        const auto reason = refusal(reply, data);
        const bool refused = !tmap.key.isEmpty()
                             && (status == 400 || status == 401 || status == 403 || status == 429
                                 || status == 498 || status == 499); // Esri: token invalid, required
        if (refused) {
            // refused by the key or its quota: not asked for every tile waiting
            auto &session = _sessions[m];
            if (status != 429)
                session.token.clear();
            session.refused = reason;
            session.refusedUntil = QDateTime::currentMSecsSinceEpoch() + REFUSED_PAUSE;
        }
        sourceDown(m, reason, refused);
        failFlight(key, reason);
        return;
    }

    if (!none && tmap.kind == TileMap::Esri && esriBlank(data))
        none = true;

    if (none) {
        data.clear();
    } else {
        data = readable(data);
        if (data.isEmpty()) {
            const auto reason = tr("Not an image");
            sourceDown(m, reason);
            failFlight(key, reason);
            return;
        }
    }

    // fresh for as long as the server says, a day where it says nothing. Never for good:
    // what is held here would answer for the tile again when the one kept goes out of date
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    qint64 fresh = now + TILE_FRESH_DEFAULT;
    static const QRegularExpression maxAge("max-age\\s*=\\s*(\\d+)",
                                           QRegularExpression::CaseInsensitiveOption);
    const auto age = maxAge.match(QString::fromLatin1(reply->rawHeader("Cache-Control")));
    if (age.hasMatch())
        fresh = now + age.captured(1).toLongLong() * 1000;

    // a layer given tells nothing of the other refused just now
    if (tmap.key.isEmpty() || now >= _sessions.value(m).refusedUntil)
        sourceUp(m);
    _fetched.insert(key, new Fetched{data, fresh}, qMax(1, int(data.size() / 1024)));

    const auto tiles = _flights.take(key);
    for (auto uid : tiles)
        landed(uid, layer, data, fresh);
}

void TileLoader::externalLoaded(quint64 key, QByteArray data)
{
    if (!_flights.contains(key))
        return;
    const int m = layerMap(key);
    if (m >= _maps.size() || _maps.at(m).kind != TileMap::External || _maps.at(m).owner != sender())
        return;

    if (!data.isEmpty() && !isImage(data)) {
        const auto reason = tr("Not an image");
        sourceDown(m, reason);
        failFlight(key, reason);
        return;
    }

    sourceUp(m);
    layerLoaded(key, data);
}

void TileLoader::layerLoaded(quint64 key, const QByteArray &data, qint64 fresh)
{
    _fetched.insert(key, new Fetched{data, fresh}, qMax(1, int(data.size() / 1024)));

    const int layer = layerIndex(key);
    const auto tiles = _flights.take(key);
    for (auto uid : tiles)
        landed(uid, layer, data, fresh);
}

void TileLoader::externalError(quint64 key, QString reason)
{
    if (!_flights.contains(key))
        return;
    const int m = layerMap(key);
    if (m >= _maps.size() || _maps.at(m).kind != TileMap::External || _maps.at(m).owner != sender())
        return;

    sourceDown(m, reason);
    failFlight(key, reason);
}

void TileLoader::landed(quint64 uid, int layer, const QByteArray &data, qint64 fresh)
{
    const auto job = _jobs.find(uid);
    if (job == _jobs.end())
        return;

    auto &l = job->layers[layer];
    if (data.isEmpty()) {
        // none here: the tile of the zoom above, to be drawn enlarged
        const int m = type(uid);
        const bool file = m < _maps.size() && _maps.at(m).kind == TileMap::File;
        // a file is looked up to its first zoom: its overview may be all there is of a place
        if (l.up < (file ? TILE_UP_FILE : TILE_UP_MAX) && level(uid) - l.up > (file ? 0 : TILE_ZOOM_MIN)) {
            l.up++;
            ask(uid, layer);
            return;
        }
        l.state = Layer::None;
    } else {
        l.state = Layer::Ready;
        l.data = data;
        l.fresh = fresh;
    }

    for (const auto &i : std::as_const(job->layers)) {
        if (i.state == Layer::Pending)
            return;
    }
    finish(uid);
}

void TileLoader::finish(quint64 uid)
{
    const auto job = _jobs.take(uid);
    emit requestCountChanged();

    const auto &base = job.layers.first();
    if (base.state != Layer::Ready) {
        failed(uid, tr("No map here"));
        return;
    }

    // the base alone, as its source gave it
    bool plain = base.up == 0;
    QList<Piece> pieces;
    qint64 fresh = 0; // the tile is fresh as long as every layer of it is
    for (const auto &layer : job.layers) {
        if (layer.state != Layer::Ready)
            continue;
        if (!pieces.isEmpty())
            plain = false;
        pieces.append({layer.data, layer.up});
        if (layer.fresh > 0)
            fresh = fresh > 0 ? qMin(fresh, layer.fresh) : layer.fresh;
    }
    if (plain) {
        done(uid, base.data, fresh);
        return;
    }

    // the names over the base, a layer of the zoom above enlarged
    _composing.insert(uid);
    QtConcurrent::run(&TileLoader::compose, pieces, int(x(uid)), int(y(uid)))
        .then(this, [this, uid, fresh, aborts = _aborts](const QByteArray &data) {
            // aborted since: answered then, and the tile may be asked anew by now
            if (aborts != _aborts)
                return;
            _composing.remove(uid);
            if (data.isEmpty())
                failed(uid, tr("Not an image"));
            else
                done(uid, data, fresh);
        });
}

QByteArray TileLoader::compose(QList<Piece> pieces, int x, int y)
{
    QImage out(TILE_SIZE, TILE_SIZE, QImage::Format_RGB32);
    out.fill(Qt::black);
    {
        QPainter painter(&out);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        bool base = true;
        for (const auto &piece : std::as_const(pieces)) {
            const auto image = QImage::fromData(piece.data);
            if (image.isNull()) {
                if (base)
                    return {};
                continue;
            }
            base = false;
            // the part of the tile above that this tile is
            const int n = 1 << piece.up;
            const qreal w = qreal(image.width()) / n;
            const qreal h = qreal(image.height()) / n;
            const QRectF part((x & (n - 1)) * w, (y & (n - 1)) * h, w, h);
            painter.drawImage(QRectF(0, 0, TILE_SIZE, TILE_SIZE), image, part);
        }
    }
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    if (!out.save(&buffer, "JPG", 90))
        return {};
    return data;
}

void TileLoader::done(quint64 uid, const QByteArray &data, qint64 fresh)
{
    _refreshing.remove(uid);
    emit tileLoaded(uid, data);

    const int m = type(uid);
    if (m < _maps.size() && _maps.at(m).keeps())
        saveTile(uid, data, fresh);
}

void TileLoader::fail(quint64 uid, const QString &reason)
{
    if (!_jobs.remove(uid))
        return; // failed already
    emit requestCountChanged();
    failed(uid, reason);
}

void TileLoader::failed(quint64 uid, const QString &reason)
{
    // one fetched anew was shown as it is kept: nobody waits for it, as a rule
    _refreshing.remove(uid);
    emit tileError(uid, reason);
}

void TileLoader::failFlight(quint64 key, const QString &reason)
{
    const auto tiles = _flights.take(key);
    for (auto uid : tiles)
        fail(uid, reason);
}

bool TileLoader::isImage(const QByteArray &data)
{
    return data.startsWith("\x89PNG") || data.startsWith("\xFF\xD8\xFF") || data.startsWith("GIF8");
}

QByteArray TileLoader::readable(const QByteArray &data)
{
    if (data.isEmpty() || isImage(data))
        return data;
    // WebP and AVIF: as the image formats of the system read them
    QByteArray out;
    const auto image = QImage::fromData(data);
    if (!image.isNull()) {
        QBuffer buffer(&out);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
    }
    return out;
}

bool TileLoader::esriBlank(const QByteArray &data)
{
    // Esri's image server answers a picture where it has no map at the zoom, never an error:
    // a grey JPEG saying map data is not yet available. The same bytes at every zoom,
    // told by size and FNV-1a sum (as in GCX, measured 2026-12-01 at the public server).
    struct Blank
    {
        qsizetype size;
        quint32 sum;
    };
    static const Blank blanks[] = {
        {2521, 0x92d9118f},
    };
    for (const auto &blank : blanks) {
        if (data.size() != blank.size)
            continue;
        quint32 hash = 0x811c9dc5;
        for (const char c : data)
            hash = (hash ^ static_cast<quint8>(c)) * 0x01000193;
        if (hash == blank.sum)
            return true;
    }
    return false;
}

// Google Map Tiles API session

void TileLoader::sessionBegin(int map)
{
    const auto &tmap = _maps.at(map);

    QJsonObject body;
    body.insert("mapType", tmap.source);
    body.insert("language", "en-US");
    body.insert("region", "US");
    if (!tmap.over.isEmpty())
        body.insert("layerTypes", QJsonArray::fromStringList(tmap.over));

    const QString address = GOOGLE_API + "/v1/createSession?key="
                            + QString::fromLatin1(QUrl::toPercentEncoding(_keys.value(tmap.key)));
    QNetworkRequest request{QUrl(address)};
    prepare(&request);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    auto reply = net->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    _sessions[map].asking = true;
    _sessionReplies.insert(reply, map);
    connect(reply, &QNetworkReply::finished, this, &TileLoader::sessionReply);
}

void TileLoader::sessionReply()
{
    auto reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();

    const auto it = _sessionReplies.constFind(reply);
    if (it == _sessionReplies.constEnd())
        return;
    const int m = it.value();
    _sessionReplies.erase(it);

    const auto body = reply->readAll();
    const auto said = QJsonDocument::fromJson(body).object();
    const auto token = said.value("session").toString();

    if (reply->error() != QNetworkReply::NoError) {
        sessionRefused(m, refusal(reply, body));
        return;
    }
    if (token.isEmpty()) {
        sessionRefused(m, tr("No session given"));
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QList<quint64> waiting;
    {
        auto &session = _sessions[m];
        session.asking = false;
        session.token = token;
        // seconds since epoch, said as a string
        session.ends = said.value("expiry").toVariant().toLongLong() * 1000;
        if (session.ends <= now)
            session.ends = now + 3600 * 1000;
        session.refused.clear();
        session.refusedUntil = 0;
        waiting.swap(session.waiting);
    }
    for (auto key : std::as_const(waiting))
        fetch(key);

    // the copyright of the view waited for the session
    if (m == _map)
        _viewportTimer.start();
}

void TileLoader::sessionRefused(int map, const QString &reason)
{
    QList<quint64> waiting;
    {
        // one refused is not held: a key put right is taken by the next tile
        auto &session = _sessions[map];
        session.asking = false;
        session.token.clear();
        session.refused = reason;
        session.refusedUntil = QDateTime::currentMSecsSinceEpoch() + REFUSED_PAUSE;
        waiting.swap(session.waiting);
    }
    sourceDown(map, reason, true);
    for (auto key : std::as_const(waiting))
        failFlight(key, reason);
}
