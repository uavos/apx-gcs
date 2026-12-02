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
#include <App/AppLog.h>
#include <App/AppSecrets.h>
#include <Fact/Fact.h>
#include <QImage>
#include <QPainter>
#include <QtConcurrent>
#include <QtMath>

#define TILE_DOWNLOAD_MAX 20000     // max tiles per area download request
#define TILE_DOWNLOAD_PARALLEL 4    // concurrent downloads
#define TILE_DOWNLOAD_TIMEOUT 15000 // [ms] transfer timeout for a tile request

#define TILE_SIZE 256
#define TILE_ZOOM_MIN 2
#define TILE_UP_MAX 5                // zoom levels above a tile its layer may be drawn of
#define TILE_LAYERS_MAX 4            // layers of a map
#define TILE_FETCHED_MAX (32 * 1024) // [KB] layer tiles held in memory

#define SESSION_MARGIN 60000 // [ms] a session is asked anew this long before it ends
#define REFUSED_PAUSE 10000  // [ms] a server that refused is not asked again for this long

static const QString ESRI_SERVER = QStringLiteral(
    "https://server.arcgisonline.com/ArcGIS/rest/services");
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

    f_area = new Fact(this,
                      "area",
                      tr("Download visible area"),
                      tr("Cache map tiles of the visible area"),
                      Group,
                      "map-outline");

    f_zoom = new Fact(f_area,
                      "zoom",
                      tr("Max zoom"),
                      tr("Max zoom level to download"),
                      Int | PersistentValue,
                      "magnify-plus-outline");
    f_zoom->setMin(2);
    f_zoom->setMax(20);
    f_zoom->setDefaultValue(18);
    connect(f_zoom, &Fact::valueChanged, this, &TileLoader::updateAreaInfo);

    f_cache = new Fact(f_area,
                       "cache",
                       tr("Cache size"),
                       tr("Cached map tiles on disk"),
                       NoFlags,
                       "database");
    connect(f_area, &Fact::triggered, this, &TileLoader::updateCacheInfo);
    connect(&_cacheInfoWatcher, &QFutureWatcherBase::finished, this, &TileLoader::cacheInfoReady);
    connect(&_areaInfoWatcher, &QFutureWatcherBase::finished, this, &TileLoader::areaInfoReady);

    f_download = new Fact(f_area,
                          "download",
                          tr("Download"),
                          tr("Download tiles of the visible area"),
                          Action | Apply,
                          "download");
    f_download->setOption(ShowDisabled); // keep the status text visible when disabled
    connect(f_download, &Fact::triggered, this, &TileLoader::downloadArea);

    f_stop = new Fact(f_area, "stop", tr("Stop"), tr("Stop area download"), Action | Stop, "stop");
    f_stop->setVisible(false);
    connect(f_stop, &Fact::triggered, this, &TileLoader::areaStop);

    // no downloads in offline mode
    connect(f_offline, &Fact::valueChanged, this, &TileLoader::updateAreaInfo);
    f_download->setEnabled(false);

    // tiles not drawn while offline are asked when online again
    connect(f_offline, &Fact::valueChanged, this, [this]() {
        if (!f_offline->value().toBool())
            emit tilesChanged();
    });

    net = new QNetworkAccessManager(this);

    // providers ask an application to say who it is
    userAgent = QString("APX-GCS/%1").arg(QCoreApplication::applicationVersion()).toUtf8();

    connect(this, &TileLoader::requestCountChanged, this, &TileLoader::updateStatus);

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
    _areaQueue.clear();
    _areaActive.clear();
    abort();
    _areaInfoWatcher.waitForFinished();
    _cacheInfoWatcher.waitForFinished();
}

void TileLoader::updateStatus()
{
    if (_areaTotal > 0) {
        // area download progress: on the loader page, on the area page and on the stop button
        const int percent = qMax(1, _areaDone * 100 / _areaTotal);
        const auto status = QString("%1/%2").arg(_areaDone).arg(_areaTotal);
        setValue(status);
        setProgress(percent);
        f_area->setValue(status);
        f_area->setProgress(percent);
        f_stop->setTitle(QString("%1 %2 (%3%)").arg(tr("Stop")).arg(status).arg(percent));
        return;
    }
    f_area->setValue(QVariant());
    f_area->setProgress(-1);
    f_stop->setTitle(tr("Stop"));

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
    const auto providers = TileMaps::providers();
    if (!providers.contains(provider))
        provider = providers.first();

    int m = TileMaps::find(provider, type);
    if (m < 0) {
        for (int i = 0; i < _maps.size(); ++i) {
            const auto &tmap = _maps.at(i);
            if (tmap.provider != provider)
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
    updateAreaInfo();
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
    }
    reset();
    emit mapChanged();
    updateAreaInfo();
}

void TileLoader::setCustomMap(QString address, QString attribution, QString keep)
{
    const int m = TileMaps::find(TileMaps::custom, "map");
    if (m < 0)
        return;

    address = address.trimmed();
    attribution = attribution.trimmed();
    const auto k = TileMaps::keep(keep.trimmed().toLower());

    auto &tmap = _maps[m];
    const bool moved = tmap.source != address;
    if (!moved && tmap.attribution == attribution && tmap.keep == k)
        return;

    tmap.source = address;
    tmap.attribution = attribution;
    tmap.keep = k;

    if (moved) {
        // tiles of the address before are not this one's
        _down.remove(m);
        reset();
    }
    emit mapChanged();
    updateAreaInfo();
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

    if (map.kind == TileMap::Template) {
        const auto &s = map.source;
        const bool http = s.startsWith("http://", Qt::CaseInsensitive)
                          || s.startsWith("https://", Qt::CaseInsensitive);
        if (!http || !s.contains("{z}") || !s.contains("{x}") || !s.contains("{y}"))
            return tr("Tiles address is not set");
    }
    return {};
}

QString TileLoader::mapPath(int map) const
{
    const auto &tmap = _maps.at(map);
    QString name = tmap.id();
    if (tmap.provider == TileMaps::custom) {
        // tiles of another address are another map's
        const auto hash = QCryptographicHash::hash(tmap.source.toUtf8(), QCryptographicHash::Md5);
        name += '-' + QString::fromLatin1(hash.toHex().left(8));
    }
    return cachePath() + '/' + name;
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
        emit mapChanged();
}

void TileLoader::sourceUp(int map)
{
    if (!_down.remove(map))
        return;
    if (map == _map)
        emit mapChanged();
}

// tiles on disk: of the maps whose provider allows to keep them

bool TileLoader::readTile(quint64 uid, QByteArray *data)
{
    const auto path = tilePath(mapPath(type(uid)), uid);
    if (!QFile::exists(path))
        return false;
    if (!data)
        return true;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    *data = file.readAll();
    file.close();
    return !data->isEmpty();
}

void TileLoader::saveTile(quint64 uid, const QByteArray &data)
{
    const QFileInfo info(tilePath(mapPath(type(uid)), uid));
    auto dir = info.dir();
    if (!dir.exists())
        dir.mkpath(".");

    QFile file(info.filePath());
    if (file.open(QIODevice::WriteOnly)) {
        file.write(data);
        file.close();
    }
}

// tiles for the map view

void TileLoader::loadTile(quint64 uid)
{
    if (_jobs.contains(uid))
        return;

    const int m = type(uid);
    if (m < _maps.size() && _maps.at(m).keeps()) {
        QByteArray data;
        if (readTile(uid, &data)) {
            emit tileLoaded(uid, data);
            return;
        }
    }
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

    const auto tiles = _jobs.keys();
    _jobs.clear();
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
    if (_jobs.contains(uid))
        return;

    const int m = type(uid);
    if (m >= _maps.size()) {
        failed(uid, tr("Unknown map"));
        return;
    }
    const auto &tmap = _maps.at(m);

    const auto reason = f_offline->value().toBool() ? tr("Offline mode") : locked(tmap);
    if (!reason.isEmpty()) {
        failed(uid, reason);
        return;
    }

    // past the zoom a map has, the deepest there is, enlarged
    const int up = qMax(0, level(uid) - tmap.maxZoom);
    const int layers = tmap.layers();
    if (up > TILE_UP_MAX || layers > TILE_LAYERS_MAX) {
        failed(uid, tr("No map at this zoom"));
        return;
    }

    Job job;
    for (int i = 0; i < layers; ++i) {
        Layer layer;
        layer.up = up;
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
        const QByteArray data = *held;
        landed(uid, layer, data);
        return;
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
    case TileMap::Esri:
        // row before column
        address = QString("%1/%2/MapServer/tile/%3/%4/%5")
                      .arg(ESRI_SERVER, layer == 0 ? tmap.source : tmap.over.at(layer - 1))
                      .arg(z)
                      .arg(ty)
                      .arg(tx);
        break;

    case TileMap::Template:
        address = tmap.source;
        address.replace("{s}", QString(QChar::fromLatin1("abc"[(tx + ty) % 3])));
        address.replace("{z}", QString::number(z));
        address.replace("{x}", QString::number(tx));
        address.replace("{y}", QString::number(ty));
        address.replace("{key}", QString::fromLatin1(QUrl::toPercentEncoding(_keys.value(tmap.key))));
        break;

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
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status > 0) {
        // Google and Mapbox say why in the answer
        const auto answer = QJsonDocument::fromJson(body).object();
        auto said = answer.value("error").toObject().value("message").toString();
        if (said.isEmpty())
            said = answer.value("message").toString();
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

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QByteArray data = reply->readAll();

    // none there: past its coverage, or a zoom it has not
    bool none = status == 404 || status == 204;

    if (!none && reply->error() != QNetworkReply::NoError) {
        const auto reason = refusal(reply, data);
        const bool refused = !tmap.key.isEmpty()
                             && (status == 400 || status == 401 || status == 403 || status == 429);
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
    } else if (!isImage(data)) {
        const auto reason = tr("Not an image");
        sourceDown(m, reason);
        failFlight(key, reason);
        return;
    }

    sourceUp(m);
    _fetched.insert(key, new QByteArray(data), qMax(1, int(data.size() / 1024)));

    const auto tiles = _flights.take(key);
    for (auto uid : tiles)
        landed(uid, layer, data);
}

void TileLoader::landed(quint64 uid, int layer, const QByteArray &data)
{
    const auto job = _jobs.find(uid);
    if (job == _jobs.end())
        return;

    auto &l = job->layers[layer];
    if (data.isEmpty()) {
        // none here: the tile of the zoom above, to be drawn enlarged
        if (l.up < TILE_UP_MAX && level(uid) - l.up > TILE_ZOOM_MIN) {
            l.up++;
            ask(uid, layer);
            return;
        }
        l.state = Layer::None;
    } else {
        l.state = Layer::Ready;
        l.data = data;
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
    for (const auto &layer : job.layers) {
        if (layer.state != Layer::Ready)
            continue;
        if (!pieces.isEmpty())
            plain = false;
        pieces.append({layer.data, layer.up});
    }
    if (plain) {
        done(uid, base.data);
        return;
    }

    // the names over the base, a layer of the zoom above enlarged
    QtConcurrent::run(&TileLoader::compose, pieces, int(x(uid)), int(y(uid)))
        .then(this, [this, uid](const QByteArray &data) {
            if (data.isEmpty())
                failed(uid, tr("Not an image"));
            else
                done(uid, data);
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

void TileLoader::done(quint64 uid, const QByteArray &data)
{
    emit tileLoaded(uid, data);

    const int m = type(uid);
    if (m < _maps.size() && _maps.at(m).keeps())
        saveTile(uid, data);

    areaFinished(uid);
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
    emit tileError(uid, reason);
    areaError(uid);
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

bool TileLoader::esriBlank(const QByteArray &data)
{
    // Esri's server answers a picture where it has no map at the zoom, never an error:
    // a grey JPEG saying map data is not yet available, a clear PNG from a layer of names.
    // The same bytes from every service and at every zoom, told by size and FNV-1a sum
    // (as in GCX, measured again 2026-12-01).
    struct Blank
    {
        qsizetype size;
        quint32 sum;
    };
    static const Blank blanks[] = {
        {2521, 0x92d9118f},
        {875, 0x75634762},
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

// area download

int TileLoader::tileX(double lon, int zoom)
{
    const double n = 1 << zoom;
    int x = static_cast<int>(std::floor((lon + 180.0) / 360.0 * n));
    return std::clamp(x, 0, static_cast<int>(n) - 1);
}
int TileLoader::tileY(double lat, int zoom)
{
    const double n = 1 << zoom;
    lat = std::clamp(lat, -85.0511, 85.0511);
    const double latRad = qDegreesToRadians(lat);
    int y = static_cast<int>(
        std::floor((1.0 - std::log(std::tan(latRad) + 1.0 / std::cos(latRad)) / M_PI) / 2.0 * n));
    return std::clamp(y, 0, static_cast<int>(n) - 1);
}

void TileLoader::setVisibleArea(double latN, double lonW, double latS, double lonE, int zoom)
{
    _visLatN = latN;
    _visLonW = lonW;
    _visLatS = latS;
    _visLonE = lonE;
    _visZoom = zoom;
    updateAreaInfo();
}

TileLoader::TileArea TileLoader::currentArea() const
{
    TileArea area;
    area.latN = _visLatN;
    area.lonW = _visLonW;
    area.latS = _visLatS;
    area.lonE = _visLonE;
    area.zoomTo = std::clamp(f_zoom->value().toInt(), 2, qMin(20, map().maxZoom));
    area.zoomFrom = std::clamp(_visZoom, 2, area.zoomTo);
    area.map = _map;
    return area;
}

QList<QPair<int, int>> TileLoader::tileColumns(double lonW, double lonE, int zoom)
{
    const int x1 = tileX(lonW, zoom);
    const int x2 = tileX(lonE, zoom);
    if (x1 <= x2)
        return {{x1, x2}};
    // the area crosses the antimeridian: west part to the last column, then from column zero
    return {{x1, (1 << zoom) - 1}, {0, x2}};
}

qint64 TileLoader::areaTilesCount(const TileArea &area)
{
    qint64 cnt = 0;
    for (int zoom = area.zoomFrom; zoom <= area.zoomTo; ++zoom) {
        const int y1 = tileY(area.latN, zoom);
        const int y2 = tileY(area.latS, zoom);
        const qint64 rows = std::abs(y2 - y1) + 1;
        for (const auto &c : tileColumns(area.lonW, area.lonE, zoom))
            cnt += rows * (c.second - c.first + 1);
        if (cnt > TILE_DOWNLOAD_MAX * 100)
            break;
    }
    return std::min<qint64>(cnt, TILE_DOWNLOAD_MAX * 100);
}

QList<quint64> TileLoader::areaTiles(const TileArea &area, int max)
{
    // tiles of the area in zoom order, up to max+1 items
    QList<quint64> list;
    for (int zoom = area.zoomFrom; zoom <= area.zoomTo; ++zoom) {
        int y1 = tileY(area.latN, zoom), y2 = tileY(area.latS, zoom);
        if (y1 > y2)
            std::swap(y1, y2);
        for (const auto &c : tileColumns(area.lonW, area.lonE, zoom)) {
            for (int x = c.first; x <= c.second; ++x) {
                for (int y = y1; y <= y2; ++y) {
                    list.append(uid(area.map, zoom, x, y));
                    if (list.size() > max)
                        return list;
                }
            }
        }
    }
    return list;
}

int TileLoader::areaMissingCount(TileArea area, QString path)
{
    // tiles of the area not found in the cache
    int cnt = 0;
    for (auto uid : areaTiles(area, TILE_DOWNLOAD_MAX)) {
        if (!QFile::exists(tilePath(path, uid)))
            cnt++;
    }
    return cnt;
}

void TileLoader::updateAreaInfo()
{
    if (_visZoom <= 0) {
        f_download->setTitle(tr("Download"));
        f_download->setEnabled(false);
        return;
    }

    if (!areaAllowed()) {
        // by the provider's terms: only a map that says so is downloaded by the area
        auto reason = locked(map());
        if (reason.isEmpty())
            reason = tr("Map provider does not allow tiles download");
        f_download->setTitle(tr("Download"));
        f_download->setDescr(reason + ": " + mapId());
        f_download->setEnabled(false);
        return;
    }

    const auto area = currentArea();
    const auto cnt = areaTilesCount(area);
    const bool offline = f_offline->value().toBool();

    f_download->setDescr(tr("Download tiles of the visible area")
                         + QString(" z%1-%2, %3").arg(area.zoomFrom).arg(area.zoomTo).arg(mapId()));

    if (cnt > TILE_DOWNLOAD_MAX) {
        f_download->setTitle(QString("%1 %2").arg(tr("Too many tiles")).arg(cnt));
        f_download->setEnabled(false);
        return;
    }

    // total count is shown immediately, missing tiles are counted in a worker thread
    f_download->setTitle(QString("%1 %2 (~%3 MB)").arg(tr("Download")).arg(cnt).arg(cnt * 20 / 1024));
    f_download->setEnabled(!offline);

    if (_areaInfoWatcher.isRunning()) {
        _areaInfoDirty = true; // restart when finished
        return;
    }
    _areaInfoDirty = false;
    _areaInfoWatcher.setFuture(
        QtConcurrent::run(&TileLoader::areaMissingCount, area, mapPath(area.map)));
}

void TileLoader::areaInfoReady()
{
    if (_areaInfoDirty) {
        // area changed while counting
        updateAreaInfo();
        return;
    }
    if (_visZoom <= 0 || !areaAllowed())
        return;

    const auto area = currentArea();
    const auto cnt = areaTilesCount(area);
    if (cnt > TILE_DOWNLOAD_MAX)
        return;

    const int missing = _areaInfoWatcher.result();
    if (missing == 0) {
        f_download->setTitle(QString("%1 %2").arg(tr("Cached")).arg(cnt));
        f_download->setEnabled(false);
        return;
    }
    // missing/total and estimated size (~20 KB per tile)
    f_download->setTitle(
        QString("%1 %2/%3 (~%4 MB)").arg(tr("Download")).arg(missing).arg(cnt).arg(missing * 20 / 1024));
    f_download->setEnabled(!f_offline->value().toBool());
}

void TileLoader::downloadArea()
{
    if (f_offline->value().toBool()) {
        apxMsgW() << tr("Offline mode, tiles download disabled");
        return;
    }
    if (!_areaQueue.isEmpty() || !_areaActive.isEmpty()) {
        apxMsgW() << tr("Map download in progress");
        return;
    }
    if (_visZoom <= 0) {
        apxMsgW() << tr("Map area is not visible");
        return;
    }
    if (!areaAllowed()) {
        apxMsgW() << tr("Map provider does not allow tiles download").append(": ") << mapId();
        return;
    }

    const auto area = currentArea();
    const auto queue = areaTiles(area, TILE_DOWNLOAD_MAX);
    if (queue.size() > TILE_DOWNLOAD_MAX) {
        apxMsgW() << tr("Too many tiles to download, reduce the area or max zoom");
        return;
    }
    if (queue.isEmpty())
        return;

    _areaQueue = queue;
    _areaRetried.clear();
    _areaTotal = queue.size();
    _areaDone = 0;
    apxMsg() << tr("Downloading map tiles").append(':') << _areaTotal
             << QString("(z%1-%2)").arg(area.zoomFrom).arg(area.zoomTo);
    areaNext();
}

void TileLoader::areaNext()
{
    if (!_areaQueue.isEmpty()) {
        // tiles can't be asked any more: not tried one by one
        const int m = type(_areaQueue.first());
        const bool allowed = m < _maps.size() && _maps.at(m).keep == TileKeep::Regions
                             && locked(_maps.at(m)).isEmpty();
        if (!allowed || f_offline->value().toBool()) {
            apxMsgW() << tr("Map tiles download stopped");
            areaStop();
            return;
        }
    }

    while (_areaActive.size() < TILE_DOWNLOAD_PARALLEL && !_areaQueue.isEmpty()) {
        auto uid = _areaQueue.takeFirst();
        if (readTile(uid, nullptr)) {
            _areaDone++; // already cached
            continue;
        }
        _areaActive.insert(uid);
        request(uid);
    }
    updateAreaStatus();
}

void TileLoader::areaFinished(quint64 uid)
{
    if (!_areaActive.remove(uid))
        return;
    _areaDone++;
    areaNext();
}

void TileLoader::areaError(quint64 uid)
{
    if (!_areaActive.remove(uid))
        return;
    if (_areaRetried.contains(uid)) {
        _areaDone++; // give up
    } else {
        _areaRetried.insert(uid);
        _areaQueue.append(uid); // retry later
    }
    areaNext();
}

void TileLoader::updateAreaStatus()
{
    const bool active = !(_areaQueue.isEmpty() && _areaActive.isEmpty());

    if (!active && _areaTotal > 0) {
        apxMsg() << tr("Map tiles download finished").append(':') << _areaDone;
        _areaTotal = 0;
        updateCacheInfo();
        updateAreaInfo();
    }

    // menu: show stop instead of download, lock settings while downloading
    f_download->setVisible(!active);
    f_stop->setVisible(active);
    f_offline->setEnabled(!active);
    f_zoom->setEnabled(!active);

    updateStatus(); // progress bar and counter
}

void TileLoader::areaStop()
{
    _areaQueue.clear();
    _areaActive.clear();
    _areaRetried.clear();
    _areaTotal = 0;
    updateAreaStatus();
}

// cache on disk

void TileLoader::updateCacheInfo()
{
    if (_cacheInfoWatcher.isRunning()) {
        _cacheInfoDirty = true; // restart when finished
        return;
    }
    _cacheInfoDirty = false;
    const auto path = cachePath();
    _cacheInfoWatcher.setFuture(QtConcurrent::run([path]() {
        quint64 size = 0;
        uint cnt = 0;
        QDirIterator it(path, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            size += it.fileInfo().size();
            cnt++;
        }
        return QPair<quint64, uint>(size, cnt);
    }));
}

void TileLoader::cacheInfoReady()
{
    const auto r = _cacheInfoWatcher.result();
    f_cache->setValue(QString("%1 (%2 MB)").arg(r.second).arg(r.first / (1024 * 1024)));
    if (_cacheInfoDirty)
        updateCacheInfo();
}
