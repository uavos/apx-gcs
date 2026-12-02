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
#pragma once

#include <QFutureWatcher>
#include <QtCore>
#include <QtNetwork>

#include <App/AppDirs.h>
#include <Fact/Fact.h>

#include "TileMaps.h"

class TileLoader : public Fact
{
    Q_OBJECT

    Q_PROPERTY(int requestCount READ requestCount NOTIFY requestCountChanged)

    // the map drawn, as the map settings are resolved
    Q_PROPERTY(QStringList mapProviders READ mapProviders CONSTANT)
    Q_PROPERTY(QString mapProvider READ mapProvider NOTIFY mapChanged)
    Q_PROPERTY(QStringList mapTypes READ mapTypes NOTIFY mapChanged)
    Q_PROPERTY(QString mapType READ mapType NOTIFY mapChanged)
    Q_PROPERTY(QString mapId READ mapId NOTIFY mapChanged)
    Q_PROPERTY(QString mapAttribution READ mapAttribution NOTIFY mapChanged)
    // why the map draws no tiles: a key not set, a server that refused
    Q_PROPERTY(QString mapNotice READ mapNotice NOTIFY mapChanged)

public:
    TileLoader(Fact *parent = nullptr);
    ~TileLoader();

    static TileLoader *instance() { return _instance; }

    Fact *f_offline;

    // download visible area to cache
    Fact *f_area; // group, value is the estimated tiles count
    Fact *f_zoom;
    Fact *f_cache;
    Fact *f_download;
    Fact *f_stop;

    // map settings, set by the map view
    // names not known are resolved to what there is: the first provider, its first type
    Q_INVOKABLE void setMap(QString provider, QString type);
    Q_INVOKABLE void setCustomMap(QString address, QString attribution, QString keep);

    // visible map area, reported by the map view
    Q_INVOKABLE void setVisibleArea(double latN, double lonW, double latS, double lonE, int zoom);

    QStringList mapProviders() const { return TileMaps::providers(); }
    QString mapProvider() const { return map().provider; }
    QStringList mapTypes() const { return TileMaps::types(map().provider); }
    QString mapType() const { return map().type; }
    QString mapId() const { return map().id(); }
    QString mapAttribution() const { return map().attribution; }
    QString mapNotice() const;

    static inline quint64 uid(quint8 type, quint8 level, quint32 x, quint32 y)
    {
        return ((quint64) type << 56) | ((quint64) level << 48) | ((quint64) x << 24) | (quint64) y;
    }
    static inline quint8 type(quint64 uid) { return (uid >> 56) & (((quint64) 1 << 8) - 1); }
    static inline quint8 level(quint64 uid) { return (uid >> 48) & (((quint64) 1 << 8) - 1); }
    static inline quint32 x(quint64 uid) { return (uid >> 24) & (((quint64) 1 << 24) - 1); }
    static inline quint32 y(quint64 uid) { return uid & (((quint64) 1 << 24) - 1); }

    static auto basename(quint64 uid)
    {
        return QString("%1%2")
            .arg(x(uid), 6, 16, QChar('0'))
            .arg(y(uid), 6, 16, QChar('0'))
            .toUpper();
    }
    static auto cachePath() { return AppDirs::storage().absoluteFilePath("maps"); }
    static auto tilePath(const QString &mapPath, quint64 uid)
    {
        return QStringList({mapPath, QString::number(level(uid)), basename(uid)}).join('/');
    }
    static int tileX(double lon, int zoom);
    static int tileY(double lat, int zoom);

protected:
    void updateStatus();

private:
    static TileLoader *_instance;

    // maps: the table, with the custom map as the settings say it
    QList<TileMap> _maps;
    int _map{};
    // keys of the providers: secrets of the application, as they are known
    QHash<QString, QString> _keys;
    void setKey(QString name, QString key);
    void loadKey();
    const TileMap &map() const { return _maps.at(_map); }
    // why no tile of the map can be asked: a key or an address not set
    QString locked(const TileMap &map) const;
    // folder the tiles of the map are kept in
    QString mapPath(int map) const;

    // maps whose source did not answer, with what it said: reported once until it answers again
    QHash<int, QString> _down;
    void sourceDown(int map, const QString &reason, bool refused = false);
    void sourceUp(int map);

    // downloader
    QNetworkAccessManager *net;
    QByteArray userAgent;
    void prepare(QNetworkRequest *request);
    // what a server said of a refusal, never the address: a key may be in it
    static QString refusal(QNetworkReply *reply, const QByteArray &body);

    // A tile is drawn of layers: the base and the names over it. A layer's tile is asked
    // at the tile's zoom or, where its source has none there, at the zoom above,
    // to be drawn enlarged.
    struct Layer
    {
        enum State {
            Pending,
            Ready,
            None,
        };
        State state{Pending};
        int up{}; // zoom levels above the tile
        QByteArray data;
    };
    struct Job
    {
        QList<Layer> layers;
    };
    QHash<quint64, Job> _jobs; // tiles asked, by uid

    // layer tiles on their way, with the tiles waiting for each
    QHash<quint64, QList<quint64>> _flights;
    QHash<QNetworkReply *, quint64> _replies;
    // layer tiles fetched recently, empty for none there: several tiles are drawn of one above
    QCache<quint64, QByteArray> _fetched;

    static quint64 layerKey(quint64 uid, int layer, int up);
    static int layerMap(quint64 key);
    static int layerIndex(quint64 key);

    void request(quint64 uid);
    void ask(quint64 uid, int layer);
    void fetch(quint64 key);
    void landed(quint64 uid, int layer, const QByteArray &data);
    void finish(quint64 uid);
    void done(quint64 uid, const QByteArray &data);
    void fail(quint64 uid, const QString &reason);
    void failed(quint64 uid, const QString &reason);
    void failFlight(quint64 key, const QString &reason);

    // layers drawn to one image, in a worker thread
    struct Piece
    {
        QByteArray data;
        int up;
    };
    static QByteArray compose(QList<Piece> pieces, int x, int y);

    static bool isImage(const QByteArray &data);
    static bool esriBlank(const QByteArray &data);

    // Google Map Tiles API: a tile is asked with a session of its kind of map.
    // A refusal is held here for every map that asks a key.
    struct Session
    {
        QString token;
        qint64 ends{}; // [ms] since epoch
        bool asking{};
        QList<quint64> waiting; // layer tiles to fetch when the session is known
        QString refused;        // what the server said
        qint64 refusedUntil{};  // [ms] since epoch, not asked again before
    };
    QHash<int, Session> _sessions; // by map
    QHash<QNetworkReply *, int> _sessionReplies;
    void sessionBegin(int map);
    void sessionRefused(int map, const QString &reason);

    // everything asked of the sources is dropped, to be asked anew
    void reset();

    int requestCount() { return _jobs.size(); }

    // tile on disk
    bool readTile(quint64 uid, QByteArray *data);
    void saveTile(quint64 uid, const QByteArray &data);

    // visible area
    double _visLatN{}, _visLonW{}, _visLatS{}, _visLonE{};
    int _visZoom{};

    struct TileArea
    {
        double latN, lonW, latS, lonE;
        int zoomFrom, zoomTo;
        int map;
    };
    TileArea currentArea() const;
    // an area is downloaded of a map whose provider allows it only
    bool areaAllowed() const { return map().keep == TileKeep::Regions && locked(map()).isEmpty(); }

    // tile columns [x1..x2] of the area at zoom level, two ranges when crossing the antimeridian
    static QList<QPair<int, int>> tileColumns(double lonW, double lonE, int zoom);
    static qint64 areaTilesCount(const TileArea &area);
    static QList<quint64> areaTiles(const TileArea &area, int max);
    // runs in a worker thread, filesystem only
    static int areaMissingCount(TileArea area, QString path);

    // tiles count on the download button, missing tiles are counted in a worker thread
    QFutureWatcher<int> _areaInfoWatcher;
    bool _areaInfoDirty{};
    void updateAreaInfo();
    void areaInfoReady();

    // cache statistics, computed in a worker thread
    QFutureWatcher<QPair<quint64, uint>> _cacheInfoWatcher;
    bool _cacheInfoDirty{};
    void cacheInfoReady();

    // area download queue
    QList<quint64> _areaQueue;
    QSet<quint64> _areaActive;
    QSet<quint64> _areaRetried;
    int _areaTotal{};
    int _areaDone{};
    void areaNext();
    void areaFinished(quint64 uid);
    void areaError(quint64 uid);
    void updateAreaStatus();

private slots:
    void secretChanged(QString name);

    void fetched();
    void sessionReply();

    void downloadArea();
    void areaStop();
    void updateCacheInfo();

public slots:
    void loadTile(quint64 uid);
    void loadCancel(quint64 uid);
    void abort();

signals:
    void tileLoaded(quint64 uid, QByteArray data);
    void tileError(quint64 uid, QString errorString);

    void requestCountChanged();

    void mapChanged();
    // tiles drawn are no longer what their source gives: to be asked anew
    void tilesChanged();
};
