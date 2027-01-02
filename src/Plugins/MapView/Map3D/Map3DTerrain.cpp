/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2026, Aliaksei Stratsilatau <sa@uavos.com>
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
#include "Map3DTerrain.h"

#include <QtConcurrent>

using namespace map3d;

namespace {

// Mapzen terrain tiles, open data on AWS: height = R * 256 + G + B / 256 - 32768 [m]
const char *ElevUrl = "https://s3.amazonaws.com/elevation-tiles-prod/terrarium/%1/%2/%3.png";
// the data is about 30 m a sample at its best: no use to ask closer
constexpr int ElevMaxZoom = 14;
// a tile takes the heights of the tile three zooms above: a sample for a cell
constexpr int ElevZoomShift = 3;
// heights asked for a point
constexpr int ElevPointZoom = 11;
// below this the sea floor is cut off
constexpr float ElevFloor = -500;

constexpr int MaxTiles = 700;      // kept
constexpr int MaxLoading = 16;     // loaded at once
constexpr int MaxElevTiles = 160;  // heights kept, 256 kB each
constexpr qint64 RetryPause = 30000;   // [ms] before what failed is asked again
constexpr qint64 RetryPauseMax = 480000; // [ms] at most, when it is given again and again
constexpr qint64 WaitTimeout = 30000;  // [ms] the loader is waited for a picture
constexpr int ImageUpMax = Map3DTerrain::PictureUpMax;

ElevPtr decodeElev(const QByteArray &data, const TileId &id)
{
    QImage img = QImage::fromData(data);
    if (img.isNull() || img.width() != img.height() || img.width() < 2)
        return {};
    img = img.convertToFormat(QImage::Format_RGB888);
    auto e = QSharedPointer<ElevTile>::create();
    e->id = id;
    e->size = img.width();
    e->h.resize(e->size * e->size);
    float *dst = e->h.data();
    for (int y = 0; y < e->size; ++y) {
        const uchar *p = img.constScanLine(y);
        for (int x = 0; x < e->size; ++x, p += 3)
            *dst++ = qMax(ElevFloor, p[0] * 256.f + p[1] + p[2] / 256.f - 32768.f);
    }
    return e;
}

ElevPtr readElev(const QString &path, const TileId &id)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return decodeElev(f.readAll(), id);
}

void writeElev(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(data);
    f.commit();
}

struct Built
{
    QByteArray vertices;
    QList<QImage> mips;
    float hmin{};
    float hmax{};
};

// the picture and the grid of a tile, in a worker thread
Built build(const TileId &id, const QByteArray &image, int imageUp, const ElevPtr &elev)
{
    Built r;

    // picture with its smaller copies. Square, a power of two on a side: drawn anywhere
    QImage img;
    if (!image.isEmpty())
        img = QImage::fromData(image);
    if (img.isNull()) {
        img = QImage(1, 1, QImage::Format_RGBA8888);
        img.fill(QColor(0x4a, 0x50, 0x56));
    } else {
        // Of a tile above: the part of it the tile is, enlarged. Every pixel is taken
        // between the pixels of that picture around its place there, the ones past the
        // part too: the tiles beside take theirs the same way, and no seam is left
        if (imageUp > 0) {
            img = img.convertToFormat(QImage::Format_RGBA8888);
            const int n = 1 << imageUp;
            const int out = imageUp <= 2 ? 256 : imageUp <= 4 ? 128 : 64;
            const int w = img.width(), h = img.height();
            const double x0 = (double) (id.x & (n - 1)) * w / n, kx = (double) w / n / out;
            const double y0 = (double) (id.y & (n - 1)) * h / n, ky = (double) h / n / out;
            QImage part(out, out, QImage::Format_RGBA8888);
            for (int y = 0; y < out; ++y) {
                const double fy = qBound(0.0, y0 + (y + 0.5) * ky - 0.5, h - 1.0);
                const int ya = (int) fy, yb = qMin(ya + 1, h - 1);
                const int wy = (int) ((fy - ya) * 256);
                const uchar *ra = img.constScanLine(ya);
                const uchar *rb = img.constScanLine(yb);
                uchar *dst = part.scanLine(y);
                for (int x = 0; x < out; ++x) {
                    const double fx = qBound(0.0, x0 + (x + 0.5) * kx - 0.5, w - 1.0);
                    const int xa = (int) fx, xb = qMin(xa + 1, w - 1);
                    const int wx = (int) ((fx - xa) * 256);
                    for (int c = 0; c < 4; ++c) {
                        const int top = ra[xa * 4 + c] * (256 - wx) + ra[xb * 4 + c] * wx;
                        const int bottom = rb[xa * 4 + c] * (256 - wx) + rb[xb * 4 + c] * wx;
                        *dst++ = (uchar) ((top * (256 - wy) + bottom * wy) >> 16);
                    }
                }
            }
            img = part;
        }
        const int side = imageUp > 0 ? img.width() : img.width() > 256 ? 512 : 256;
        if (img.width() != side || img.height() != side)
            img = img.scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        img = img.convertToFormat(QImage::Format_RGBA8888);
    }
    for (;;) {
        r.mips.append(img);
        if (img.width() <= 1)
            break;
        img = img.scaled(img.width() / 2,
                         img.height() / 2,
                         Qt::IgnoreAspectRatio,
                         Qt::SmoothTransformation);
    }

    // heights at the corners of the cells, with a ring around for the slopes
    constexpr int N = Map3DTerrain::Grid;
    constexpr int M = N + 3;
    QVector<float> hs(M * M, 0.f);
    if (elev) {
        const int shift = id.z - elev->id.z;
        const double scale = std::ldexp(1.0, -shift);
        const double u0 = (id.x - std::ldexp((double) elev->id.x, shift)) * scale;
        const double v0 = (id.y - std::ldexp((double) elev->id.y, shift)) * scale;
        for (int j = -1; j <= N + 1; ++j) {
            for (int i = -1; i <= N + 1; ++i) {
                hs[(j + 1) * M + (i + 1)] = elev->sample(u0 + (double) i / N * scale,
                                                         v0 + (double) j / N * scale);
            }
        }
    }
    auto H = [&hs](int i, int j) { return hs[(j + 1) * M + (i + 1)]; };

    r.vertices.resize(Map3DTerrain::VertexCount * Map3DTerrain::VertexSize);
    float *p = reinterpret_cast<float *>(r.vertices.data());
    r.hmin = r.hmax = H(0, 0);
    auto vertex = [&](int i, int j, float lower) {
        const float h = H(i, j);
        *p++ = (float) i / N;
        *p++ = (float) j / N;
        *p++ = h - lower;
        *p++ = (H(i + 1, j) - H(i - 1, j)) * (N / 2.f);
        *p++ = (H(i, j + 1) - H(i, j - 1)) * (N / 2.f);
    };
    for (int j = 0; j <= N; ++j) {
        for (int i = 0; i <= N; ++i) {
            vertex(i, j, 0);
            r.hmin = qMin(r.hmin, H(i, j));
            r.hmax = qMax(r.hmax, H(i, j));
        }
    }
    // skirt: the edges once more, lower
    const double side = id.size() * mercScale(id.north() - id.size() / 2);
    const float skirt = qBound(5.0, side * 0.05, 1500.0);
    for (int k = 0; k <= N; ++k)
        vertex(k, 0, skirt); // north
    for (int k = 0; k <= N; ++k)
        vertex(k, N, skirt); // south
    for (int k = 0; k <= N; ++k)
        vertex(0, k, skirt); // west
    for (int k = 0; k <= N; ++k)
        vertex(N, k, skirt); // east

    return r;
}

} // namespace

float ElevTile::sample(double u, double v) const
{
    // a sample is the height of the middle of its square
    const double x = qBound(0.0, u * size - 0.5, size - 1.0);
    const double y = qBound(0.0, v * size - 0.5, size - 1.0);
    const int x0 = qMin((int) x, size - 2);
    const int y0 = qMin((int) y, size - 2);
    const float fx = x - x0;
    const float fy = y - y0;
    const float *r0 = h.constData() + y0 * size + x0;
    const float *r1 = r0 + size;
    return (r0[0] * (1 - fx) + r0[1] * fx) * (1 - fy) + (r1[0] * (1 - fx) + r1[1] * fx) * fy;
}

QByteArray Map3DTerrain::indices()
{
    constexpr int N = Grid;
    QByteArray data;
    data.resize(IndexCount * sizeof(quint16));
    quint16 *p = reinterpret_cast<quint16 *>(data.data());
    for (int j = 0; j < N; ++j) {
        for (int i = 0; i < N; ++i) {
            const int a = j * (N + 1) + i;
            const int b = a + 1;
            const int c = a + (N + 1);
            const int d = c + 1;
            *p++ = a, *p++ = c, *p++ = b;
            *p++ = b, *p++ = c, *p++ = d;
        }
    }
    // skirt: between an edge and its lower copy, in the order build() puts them
    const int base = (N + 1) * (N + 1);
    for (int e = 0; e < 4; ++e) {
        for (int k = 0; k < N; ++k) {
            auto top = [e](int k) {
                switch (e) {
                case 0:
                    return k;
                case 1:
                    return N * (N + 1) + k;
                case 2:
                    return k * (N + 1);
                default:
                    return k * (N + 1) + N;
                }
            };
            const int t0 = top(k);
            const int t1 = top(k + 1);
            const int b0 = base + e * (N + 1) + k;
            const int b1 = b0 + 1;
            *p++ = t0, *p++ = b0, *p++ = t1;
            *p++ = t1, *p++ = b0, *p++ = b1;
        }
    }
    return data;
}

Map3DTerrain::Map3DTerrain(QObject *parent)
    : QObject(parent)
    , m_net(new QNetworkAccessManager(this))
    , m_elevCache(MaxElevTiles)
{
    m_pool.setMaxThreadCount(qBound(2, QThread::idealThreadCount() / 2, 4));

    m_waitTimer.setInterval(5000);
    connect(&m_waitTimer, &QTimer::timeout, this, &Map3DTerrain::checkWaiting);

    m_retryTimer.setSingleShot(true);
    connect(&m_retryTimer, &QTimer::timeout, this, &Map3DTerrain::tileReady);
}

void Map3DTerrain::retryAt(qint64 time)
{
    // the soonest of those told. The frame it brings tells of the others, see tile()
    if (m_retryTimer.isActive() && m_retryAt <= time)
        return;
    m_retryAt = time;
    m_retryTimer.start(qMax<qint64>(0, time - QDateTime::currentMSecsSinceEpoch()) + 100);
}

Map3DTerrain::~Map3DTerrain()
{
    // workers hold nothing of this object, their answers are dropped with it
    m_pool.clear();
    m_pool.waitForDone();
}

void Map3DTerrain::setLoader(QObject *loader)
{
    if (m_loader == loader)
        return;
    if (m_loader)
        m_loader->disconnect(this);
    m_loader = loader;
    m_map = -2; // no map is the same as the one of another loader
    if (m_loader) {
        // by name: the loader is of another plugin, known here as an object only
        connect(m_loader, SIGNAL(tileLoaded(quint64, QByteArray)), this, SLOT(imageLoaded(quint64, QByteArray)));
        connect(m_loader, SIGNAL(tileError(quint64, QString)), this, SLOT(imageError(quint64, QString)));
        connect(m_loader, SIGNAL(mapChanged()), this, SLOT(mapChanged()));
        connect(m_loader, SIGNAL(mapInfoChanged()), this, SLOT(mapChanged()));
        connect(m_loader, SIGNAL(tilesChanged()), this, SLOT(tilesChanged()));
    }
    mapChanged();
}

void Map3DTerrain::setCachePath(const QString &path)
{
    m_cachePath = path;
}

void Map3DTerrain::setRelief(bool v)
{
    if (m_relief == v)
        return;
    m_relief = v;
    clear();
    emit heightsChanged();
    emit tileReady();
}

void Map3DTerrain::mapChanged()
{
    // Told of another map, and of what the loader says about the one shown (mapInfoChanged:
    // the credits of the place looked at, a source that is down or up again). The tiles are
    // dropped for other pictures only: dropped for the credits, the ground was gone for a
    // frame every time the view came to a place of other credits.
    const int map = m_loader ? m_loader->property("mapIndex").toInt() : -1;
    const QString id = m_loader ? m_loader->property("mapId").toString() : QString();
    const int minZoom = m_loader ? m_loader->property("mapMinZoom").toInt() : 0;
    const QString notice = m_loader ? m_loader->property("mapNotice").toString() : QString();
    const bool same = m_map == map && m_mapId == id && m_minZoom == minZoom;
    const bool noticed = m_mapNotice != notice;
    m_map = map;
    m_mapId = id;
    m_minZoom = minZoom;
    m_mapNotice = notice;
    if (!same) {
        tilesChanged();
        return;
    }
    if (!noticed)
        return;
    // the source may give now what it did not: asked again with no pause
    for (const auto &tile : std::as_const(m_tiles)) {
        if (!tile->blank || tile->loading)
            continue;
        tile->pause = 0;
        tile->retry = 0;
    }
    emit tileReady();
}

void Map3DTerrain::tilesChanged()
{
    // other pictures: everything is loaded anew, the heights stay
    clear();
    emit tileReady();
}

void Map3DTerrain::clear()
{
    for (auto it = m_tiles.constBegin(); it != m_tiles.constEnd(); ++it)
        m_dropped.append(it.key());
    m_tiles.clear();
    m_wanted.clear();
    m_imageWait.clear();
    m_loading = 0;
    updateLoading();
}

QList<quint64> Map3DTerrain::takeDropped()
{
    QList<quint64> list;
    list.swap(m_dropped);
    return list;
}

void Map3DTerrain::updateLoading()
{
    const bool v = loading();
    if (v == m_wasLoading)
        return;
    m_wasLoading = v;
    if (v)
        m_waitTimer.start();
    else
        m_waitTimer.stop();
    emit loadingChanged();
}

void Map3DTerrain::frameBegin()
{
    ++m_frame;
    m_now = QDateTime::currentMSecsSinceEpoch();
    m_wanted.clear();
}

TilePtr Map3DTerrain::tile(const TileId &id, double priority)
{
    TilePtr &t = m_tiles[id.key()];
    if (!t) {
        t = TilePtr::create();
        t->id = id;
    }
    t->used = m_frame;
    // What was not given is asked again later. Not the heights alone while offline: they
    // are not loaded then, and those kept on disk were given already
    const bool again = t->blank && !(m_offline && t->picture);
    const bool retry = again && m_now > t->retry;
    if (!t->loading && (!t->ready || retry))
        m_wanted.append({priority, t});
    else if (again && !t->loading)
        retryAt(t->retry); // looked at, and not yet to be asked: a frame is drawn when it is
    return t;
}

void Map3DTerrain::frameEnd()
{
    if (!m_wanted.isEmpty() && m_loading < MaxLoading) {
        std::sort(m_wanted.begin(), m_wanted.end(), [](const Wanted &a, const Wanted &b) {
            return a.priority < b.priority;
        });
        for (const auto &w : std::as_const(m_wanted)) {
            if (m_loading >= MaxLoading)
                break;
            // a picture that is on disk comes at once, from within the call
            if (!w.tile->loading)
                startLoad(w.tile);
        }
    }
    m_wanted.clear();

    // tiles not looked at for the longest go
    if (m_tiles.size() > MaxTiles) {
        QList<TilePtr> old;
        for (const auto &t : std::as_const(m_tiles)) {
            if (t->used != m_frame)
                old.append(t);
        }
        std::sort(old.begin(), old.end(), [](const TilePtr &a, const TilePtr &b) {
            return a->used < b->used;
        });
        const int n = qMin(old.size(), m_tiles.size() - MaxTiles);
        for (int i = 0; i < n; ++i)
            drop(old.at(i));
    }
    updateLoading();
}

void Map3DTerrain::drop(const TilePtr &tile)
{
    const quint64 key = tile->id.key();
    if (tile->loading)
        --m_loading;
    tile->loading = false;
    m_tiles.remove(key);
    m_dropped.append(key);
}

TileId Map3DTerrain::elevId(const TileId &id)
{
    const int z = qBound(0, id.z - ElevZoomShift, ElevMaxZoom);
    const int shift = id.z - z;
    return TileId(z, id.x >> shift, id.y >> shift);
}

QString Map3DTerrain::elevPath(const TileId &eid) const
{
    return QString("%1/%2/%3/%4.png").arg(m_cachePath).arg(eid.z).arg(eid.x).arg(eid.y);
}

bool Map3DTerrain::elevRefused(quint64 ekey) const
{
    const auto it = m_elevFailed.constFind(ekey);
    return it != m_elevFailed.constEnd() && QDateTime::currentMSecsSinceEpoch() - it.value() < RetryPause;
}

void Map3DTerrain::startLoad(const TilePtr &tile)
{
    const quint64 key = tile->id.key();
    tile->loading = true;
    tile->building = false;
    tile->imageDone = tile->imageFailed = tile->imageNone = false;
    tile->imageUp = 0;
    tile->elevDone = tile->elevFailed = false;
    tile->image.clear();
    tile->elev.reset();
    ++m_loading;

    // heights
    if (!m_relief) {
        tile->elevDone = true;
    } else {
        wantElev(tile, elevId(tile->id));
    }

    // picture
    const QVariant map = m_loader ? m_loader->property("mapIndex") : QVariant();
    // a map that starts at a closer zoom has nothing to give of this one
    tile->imageNone = tile->id.z < m_minZoom;
    if (!map.isValid() || tile->imageNone) {
        tile->imageDone = tile->imageFailed = true;
    } else {
        askImage(tile, 0);
    }
    advance(tile);
}

// the picture of a tile, or of the tile so many zooms above it
void Map3DTerrain::askImage(const TilePtr &tile, int up)
{
    const QVariant map = m_loader ? m_loader->property("mapIndex") : QVariant();
    const TileId id(tile->id.z - up, tile->id.x >> up, tile->id.y >> up);
    const quint64 uid = ((quint64) map.toUInt() << 56) | id.key();
    m_imageWait.insert(uid, {tile->id.key(), QDateTime::currentMSecsSinceEpoch(), up});
    // answered by imageLoaded() or imageError(), which may be from within this call
    QMetaObject::invokeMethod(m_loader, "loadTile", Qt::DirectConnection, Q_ARG(quint64, uid));
}

// The heights of a tile: those of the zoom that suits it or, when they are not given
// (offline with coarser ones kept on disk, a request that failed), of the closest zoom
// above that has them. Coarser, but the ground stays where it is: a tile with no heights
// is drawn at the level of the sea, and the ground would fall there as it is looked closer
void Map3DTerrain::wantElev(const TilePtr &tile, TileId eid)
{
    for (;; eid = TileId(eid.z - 1, eid.x >> 1, eid.y >> 1)) {
        const quint64 ekey = eid.key();
        if (auto e = m_elevCache.object(ekey)) {
            tile->elev = *e;
            tile->elevDone = true;
            return;
        }
        if (!elevRefused(ekey)) {
            const bool asked = m_elevWait.contains(ekey);
            m_elevWait[ekey].append(tile->id.key());
            if (!asked)
                askElev(eid);
            return;
        }
        if (eid.z <= 0) {
            tile->elevDone = tile->elevFailed = true;
            return;
        }
    }
}

void Map3DTerrain::imageLoaded(quint64 uid, QByteArray data)
{
    imageDone(uid, data, data.isEmpty());
}

void Map3DTerrain::imageError(quint64 uid, QString reason)
{
    Q_UNUSED(reason)
    imageDone(uid, {}, true);
}

void Map3DTerrain::imageDone(quint64 uid, const QByteArray &data, bool failed)
{
    // the loader tells of every tile it loads, of the flat map too
    const auto waiting = m_imageWait.values(uid);
    if (waiting.isEmpty())
        return;
    m_imageWait.remove(uid);

    for (const auto &w : waiting) {
        const TilePtr tile = m_tiles.value(w.key);
        if (!tile || !tile->loading || tile->imageDone)
            continue;
        // Offline the pictures are those kept on disk, and they are kept of the zooms that
        // were looked at: a place seen close on the flat map has the close ones, and may
        // have none of the zooms between. A tile with no picture of its own takes a part
        // of the closest one above, enlarged, so the ground is drawn down to the pictures
        // there are, not left at the last zoom that has them all
        if (failed && m_offline && w.up < ImageUpMax && tile->id.z - w.up - 1 >= qMax(0, m_minZoom)) {
            askImage(tile, w.up + 1);
            continue;
        }
        tile->image = data;
        tile->imageFailed = failed;
        tile->imageUp = failed ? 0 : w.up;
        tile->imageDone = true;
        advance(tile);
    }
}

void Map3DTerrain::checkWaiting()
{
    // the loader drops what it was asked when the flat map asks it to: no answer comes then
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QList<quint64> late;
    for (auto it = m_imageWait.constBegin(); it != m_imageWait.constEnd(); ++it) {
        if (now - it->time > WaitTimeout)
            late.append(it.key());
    }
    for (auto uid : std::as_const(late))
        imageDone(uid, {}, true);
}

void Map3DTerrain::askElev(const TileId &eid)
{
    if (m_cachePath.isEmpty()) {
        fetchElev(eid);
        return;
    }
    const QString path = elevPath(eid);
    QtConcurrent::run(&m_pool, [path, eid]() { return readElev(path, eid); })
        .then(this, [this, eid](ElevPtr elev) {
            if (elev)
                elevLoaded(eid, elev);
            else
                fetchElev(eid);
        });
}

void Map3DTerrain::fetchElev(const TileId &eid)
{
    if (m_offline) {
        elevLoaded(eid, {});
        return;
    }
    QNetworkRequest request(QUrl(QString(ElevUrl).arg(eid.z).arg(eid.x).arg(eid.y)));
    request.setRawHeader("User-Agent",
                         QString("APX-GCS/%1").arg(QCoreApplication::applicationVersion()).toUtf8());
    request.setTransferTimeout(20000);
    auto reply = m_net->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, eid]() {
        reply->deleteLater();
        QByteArray data;
        if (reply->error() == QNetworkReply::NoError)
            data = reply->readAll();
        if (data.isEmpty()) {
            elevLoaded(eid, {});
            return;
        }
        const QString path = m_cachePath.isEmpty() ? QString() : elevPath(eid);
        QtConcurrent::run(&m_pool,
                          [path, eid, data]() {
                              auto elev = decodeElev(data, eid);
                              if (elev && !path.isEmpty())
                                  writeElev(path, data);
                              return elev;
                          })
            .then(this, [this, eid](ElevPtr elev) { elevLoaded(eid, elev); });
    });
}

void Map3DTerrain::elevLoaded(const TileId &eid, ElevPtr elev)
{
    const quint64 ekey = eid.key();
    const auto waiting = m_elevWait.take(ekey);
    m_elevAsked.remove(ekey);
    if (elev) {
        m_elevCache.insert(ekey, new ElevPtr(elev));
        m_elevFailed.remove(ekey);
    } else {
        m_elevFailed.insert(ekey, QDateTime::currentMSecsSinceEpoch());
    }
    for (auto key : waiting) {
        const TilePtr tile = m_tiles.value(key);
        if (!tile || !tile->loading || tile->elevDone)
            continue;
        if (elev) {
            tile->elev = elev;
            tile->elevDone = true;
        } else {
            // the heights of a zoom above, when there are any
            wantElev(tile, eid);
        }
        if (tile->elevDone)
            advance(tile);
    }
    if (elev)
        emit heightsChanged();
    updateLoading();
}

void Map3DTerrain::advance(const TilePtr &tile)
{
    if (!tile->loading || tile->building || !tile->imageDone || !tile->elevDone)
        return;
    // Asked again, and given no more than there is: what is drawn stays, not built and
    // not given to the renderer anew. So it does when one part came and the other, that
    // was there, did not this time: a picture is not given up for the heights, nor the
    // heights for a picture. Asked once more later, after a longer pause
    if (tile->ready) {
        const int elevZoom = tile->elev ? tile->elev->id.z : -1;
        const bool both = tile->picture && !tile->imageFailed;
        const bool better = (!tile->picture && !tile->imageFailed) || (both && tile->imageUp < tile->pictureUp)
                            || elevZoom > tile->elevZoom;
        const bool worse = (tile->picture && tile->imageFailed) || (both && tile->imageUp > tile->pictureUp)
                           || elevZoom < tile->elevZoom;
        if (!better || worse) {
            tile->loading = false;
            --m_loading;
            tile->pause = qBound(RetryPause, tile->pause * 2, RetryPauseMax);
            tile->retry = QDateTime::currentMSecsSinceEpoch() + tile->pause;
            tile->image.clear();
            tile->elev.reset();
            // no frame follows: nothing was changed
            retryAt(tile->retry);
            updateLoading();
            return;
        }
    }
    tile->building = true;

    const TileId id = tile->id;
    const QByteArray image = tile->image;
    const ElevPtr elev = tile->elev;
    const int elevZoom = elev ? elev->id.z : -1;
    const int imageUp = tile->imageUp;
    QtConcurrent::run(&m_pool, [id, image, imageUp, elev]() { return build(id, image, imageUp, elev); })
        .then(this, [this, tile, elevZoom, imageUp](Built r) {
            // dropped meanwhile, or loaded anew
            if (m_tiles.value(tile->id.key()) != tile || !tile->building)
                return;
            tile->building = false;
            tile->loading = false;
            --m_loading;

            tile->vertices = r.vertices;
            tile->mips = r.mips;
            tile->hmin = r.hmin;
            tile->hmax = r.hmax;
            tile->serial = ++m_serial;
            tile->ready = true;
            tile->picture = !tile->imageFailed;
            tile->pictureUp = tile->picture ? imageUp : 0;
            tile->flat = tile->elevFailed;
            tile->elevZoom = elevZoom;
            // a picture the map has none of is not one that failed: not asked again;
            // heights of a zoom above are asked again as those that were not given
            const bool coarse = m_relief && elevZoom < elevId(tile->id).z;
            tile->blank = (tile->imageFailed && !tile->imageNone) || tile->pictureUp > 0
                          || tile->elevFailed || coarse;
            tile->pause = RetryPause;
            tile->retry = tile->blank ? QDateTime::currentMSecsSinceEpoch() + RetryPause : 0;
            tile->image.clear();
            tile->elev.reset();

            updateLoading();
            emit tileReady();
        });
}

bool Map3DTerrain::height(double mx, double my, float *h, bool ask)
{
    if (!m_relief) {
        *h = 0;
        return true;
    }
    // the closest look there is
    for (int z = ElevMaxZoom; z >= 0; --z) {
        const TileId id = TileId::at(z, mx, my);
        const auto e = m_elevCache.object(id.key());
        if (!e)
            continue;
        const double s = id.size();
        *h = (*e)->sample((mx - id.west()) / s, (id.north() - my) / s);
        return true;
    }
    if (ask) {
        const TileId eid = TileId::at(ElevPointZoom, mx, my);
        const quint64 ekey = eid.key();
        if (!m_elevWait.contains(ekey) && !m_elevAsked.contains(ekey) && !elevRefused(ekey)) {
            m_elevAsked.insert(ekey);
            m_elevWait.insert(ekey, {});
            askElev(eid);
            updateLoading();
        }
    }
    return false;
}
