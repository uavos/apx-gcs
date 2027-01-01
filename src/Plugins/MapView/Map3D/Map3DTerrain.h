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
#pragma once

#include "Map3DGeo.h"

#include <QImage>
#include <QtCore>
#include <QtNetwork>

namespace map3d {

// heights of an elevation tile [m] above the sea, rows from the north
struct ElevTile
{
    TileId id;
    int size{}; // samples on a side
    QVector<float> h;

    // across the tile: east, south (0..1)
    float sample(double u, double v) const;
};
using ElevPtr = QSharedPointer<const ElevTile>;

// A tile of the ground: its picture of the map and its heights, as they are drawn
struct TerrainTile
{
    TileId id;

    bool ready{};        // there is something to draw
    quint32 serial{};    // of what there is to draw: another when it is loaded anew
    QByteArray vertices; // see Map3DTerrain::VertexSize
    QList<QImage> mips;  // the picture with its smaller copies, taken by the renderer
    float hmin{};
    float hmax{};
    bool picture{}; // drawn with a picture of the map, not as a grey ground
    int pictureUp{}; // zooms above the picture is of: a part of it, enlarged; 0 is its own
    bool flat{};    // drawn without heights: they were not given
    int elevZoom{-1}; // zoom of the heights drawn, -1 when there are none
    bool blank{};   // a picture or the heights were not given: asked again later
    qint64 retry{}; // [ms] since epoch, not before
    qint64 pause{}; // [ms] waited before that, longer every time nothing more is given

    // loading
    bool loading{};
    bool building{};
    bool imageDone{};
    bool imageFailed{};
    bool imageNone{}; // not asked: the map has no pictures of this zoom
    int imageUp{};    // zooms above the picture given is of
    bool elevDone{};
    bool elevFailed{};
    QByteArray image;
    ElevPtr elev;

    quint64 used{}; // frame the tile was asked for
};
using TilePtr = QSharedPointer<TerrainTile>;

} // namespace map3d

// The ground of the 3D map, in tiles of the web mercator.
// Pictures are those of the map chosen for the flat map: asked of the tiles loader
// (the Location plugin), by its slot loadTile(quint64) and its signals tileLoaded and tileError.
// Heights are the open "terrarium" tiles (Mapzen terrain on AWS), kept on disk as they come.
class Map3DTerrain : public QObject
{
    Q_OBJECT

public:
    explicit Map3DTerrain(QObject *parent = nullptr);
    ~Map3DTerrain() override;

    // A tile is a grid of Grid x Grid cells with a skirt down its edges, that hides the gaps
    // between tiles of different detail. A vertex is 5 floats: east and south across
    // the tile (0..1), height [m], height change across the tile to the east and to the south [m]
    static constexpr int Grid = 32;
    static constexpr int VertexSize = 5 * sizeof(float);
    static constexpr int VertexCount = (Grid + 1) * (Grid + 1) + 4 * (Grid + 1);
    static constexpr int IndexCount = Grid * Grid * 6 + 4 * Grid * 6;
    static QByteArray indices(); // quint16, the same for every tile

    static constexpr int MaxZoom = 19;
    // zooms above a tile its picture may be taken of, when it has none of its own
    static constexpr int PictureUpMax = 6;

    void setLoader(QObject *loader);
    QObject *loader() const { return m_loader; }
    void setCachePath(const QString &path);
    void setOffline(bool v) { m_offline = v; }
    bool offline() const { return m_offline; }
    void setRelief(bool v);
    bool relief() const { return m_relief; }
    // the least zoom the map has pictures of
    int minZoom() const { return m_minZoom; }

    // A frame asks for the tiles it draws, the most wanted with the least priority value.
    // Those not there yet are loaded in that order, a few at a time
    void frameBegin();
    map3d::TilePtr tile(const map3d::TileId &id, double priority);
    void frameEnd();

    // Height of the ground at a point of the plane, of the heights loaded so far.
    // ask: load the heights there when there are none
    bool height(double mx, double my, float *h, bool ask = false);

    // tiles that are no more, for the renderer to forget
    QList<quint64> takeDropped();

    void clear();
    bool loading() const { return m_loading > 0 || !m_elevWait.isEmpty(); }

signals:
    void tileReady();
    void heightsChanged();
    void loadingChanged();

private slots:
    void imageLoaded(quint64 uid, QByteArray data);
    void imageError(quint64 uid, QString reason);
    void mapChanged();
    void tilesChanged();
    void checkWaiting();

private:
    // the map the tiles are of
    int m_map{-2};
    QString m_mapId;
    QString m_mapNotice;
    int m_minZoom{};
    // a frame is asked for when what failed may be asked again: nothing else draws a view
    // that stands still
    QTimer m_retryTimer;
    qint64 m_retryAt{};
    void retryAt(qint64 time);

    QPointer<QObject> m_loader;
    QString m_cachePath;
    bool m_offline{};
    bool m_relief{true};

    QHash<quint64, map3d::TilePtr> m_tiles;
    QList<quint64> m_dropped;
    quint64 m_frame{};
    qint64 m_now{};
    quint32 m_serial{};
    int m_loading{};
    bool m_wasLoading{};

    struct Wanted
    {
        double priority;
        map3d::TilePtr tile;
    };
    QList<Wanted> m_wanted;

    // pictures asked of the loader, by its name of the tile
    struct Waiting
    {
        quint64 key;
        qint64 time;
        int up; // zooms above the tile the picture asked is of
    };
    QMultiHash<quint64, Waiting> m_imageWait;
    void askImage(const map3d::TilePtr &tile, int up);
    QTimer m_waitTimer;

    // heights
    QNetworkAccessManager *m_net;
    QThreadPool m_pool;
    QCache<quint64, map3d::ElevPtr> m_elevCache;
    QHash<quint64, QList<quint64>> m_elevWait; // tiles waiting for the heights on their way
    QHash<quint64, qint64> m_elevFailed;       // [ms] since epoch
    QSet<quint64> m_elevAsked;                 // asked for a point, with no tile waiting

    static map3d::TileId elevId(const map3d::TileId &id);
    QString elevPath(const map3d::TileId &eid) const;
    bool elevRefused(quint64 ekey) const;
    void askElev(const map3d::TileId &eid);
    void fetchElev(const map3d::TileId &eid);
    void elevLoaded(const map3d::TileId &eid, map3d::ElevPtr elev);

    void startLoad(const map3d::TilePtr &tile);
    void wantElev(const map3d::TilePtr &tile, map3d::TileId eid);
    void imageDone(quint64 uid, const QByteArray &data, bool failed);
    void advance(const map3d::TilePtr &tile);
    void drop(const map3d::TilePtr &tile);
    void updateLoading();
};
