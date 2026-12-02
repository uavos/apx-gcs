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
        tmap.keep = TileKeep::None; // kept by the plugin, as it sees fit
        tmap.night = false;
        tmap.owner = source;
        _maps.append(tmap);
    }
    apxConsole() << tr("Map provider added").append(':') << provider;
    emit mapsChanged();
    return true;
}

void TileLoader::setVisibleArea(double latN, double lonW, double latS, double lonE, int zoom)
{
    emit visibleAreaChanged(latN, lonW, latS, lonE, zoom);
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
    return {};
}

QString TileLoader::mapPath(int map) const
{
    return cachePath() + '/' + _maps.at(map).id();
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

    // a plugin is asked offline too: it may keep tiles of its own
    const bool offline = f_offline->value().toBool() && tmap.kind != TileMap::External;
    const auto reason = offline ? tr("Offline mode") : locked(tmap);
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
    _fetched.insert(key, new QByteArray(data), qMax(1, int(data.size() / 1024)));

    const int layer = layerIndex(key);
    const auto tiles = _flights.take(key);
    for (auto uid : tiles)
        landed(uid, layer, data);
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
