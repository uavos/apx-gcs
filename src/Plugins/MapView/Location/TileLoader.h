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

#include <QtCore>
#include <QtNetwork>

#include <App/AppDirs.h>
#include <Fact/Fact.h>

#include "PMTiles.h"
#include "TileCache.h"
#include "TileMaps.h"

class TileLoader : public Fact
{
    Q_OBJECT

    Q_PROPERTY(int requestCount READ requestCount NOTIFY requestCountChanged)

    // the map drawn, as the map settings are resolved
    Q_PROPERTY(QStringList mapProviders READ mapProviders NOTIFY mapsChanged)
    Q_PROPERTY(QString mapProvider READ mapProvider NOTIFY mapChanged)
    Q_PROPERTY(QStringList mapTypes READ mapTypes NOTIFY mapChanged)
    Q_PROPERTY(QString mapType READ mapType NOTIFY mapChanged)
    Q_PROPERTY(QString mapId READ mapId NOTIFY mapChanged)
    // index of the map drawn in maps(): the map of a tile's uid, for those that ask tiles themselves
    Q_PROPERTY(int mapIndex READ mapIndex NOTIFY mapChanged)
    // the least zoom the map drawn has tiles of: none are given of the zooms below
    Q_PROPERTY(int mapMinZoom READ mapMinZoom NOTIFY mapChanged)
    Q_PROPERTY(QString mapAttribution READ mapAttribution NOTIFY mapInfoChanged)
    // why the map draws no tiles: a key not set, a server that refused
    Q_PROPERTY(QString mapNotice READ mapNotice NOTIFY mapInfoChanged)

public:
    TileLoader(Fact *parent = nullptr);
    ~TileLoader();

    static TileLoader *instance() { return _instance; }

    Fact *f_offline;

    // maps in PMTiles files
    Fact *f_pmtiles;
    Fact *f_pmtiles_add;
    Fact *f_pmtiles_files; // paths of the files, kept with the settings
    Fact *f_pmtiles_folder;
    Fact *f_pmtiles_folders; // paths of the folders, kept with the settings

    // maps of the tile servers the user gave the address of
    Fact *f_servers;
    Fact *f_servers_add;
    Fact *f_servers_list; // the servers, kept with the settings

    // map settings, set by the map view
    // names not known are resolved to what there is: the first provider, its first type
    Q_INVOKABLE void setMap(QString provider, QString type);

    // A provider of another plugin. Its maps are listed with ours, chosen in the same map
    // settings and drawn through this loader; the tiles are the plugin's to give.
    // source is asked with its slot
    //   requestTile(quint64 id, QString type, int zoom, int x, int y)
    // and answers with its signals
    //   tileLoaded(quint64 id, QByteArray data)   - an image, or empty where there is no tile
    //   tileError(quint64 id, QString reason)
    // maps is a list of {type, title, attribution, maxZoom}.
    // The plugin may add facts of its own to this menu, the loader is their parent.
    Q_INVOKABLE bool addProvider(QObject *source, QString provider, QVariantList maps);

    // visible map area, reported by the map view and told to the plugins: visibleAreaChanged()
    Q_INVOKABLE void setVisibleArea(double latN, double lonW, double latS, double lonE, int zoom);

    // every map there is: the loader's own, then those of other plugins. A tile's map is its index
    const QList<TileMap> &maps() const { return _maps; }

    QStringList mapProviders() const { return TileMaps::providers(_maps); }
    QString mapProvider() const { return map().provider; }
    QStringList mapTypes() const { return TileMaps::types(_maps, map().provider); }
    QString mapType() const { return map().type; }
    QString mapId() const { return map().id(); }
    int mapIndex() const { return _map; }
    int mapMinZoom() const { return map().minZoom; }
    QString mapAttribution() const;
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
    // tiles to be removed are moved here first; no provider has a name with a dot
    static auto removedPath() { return cachePath() + "/.removed"; }

protected:
    void updateStatus();

private:
    static TileLoader *_instance;

    // maps: the table, then the maps other plugins added
    QList<TileMap> _maps;
    int _map{};
    // keys of the providers: secrets of the application, as they are known
    QHash<QString, QString> _keys;
    void setKey(QString name, QString key);
    void loadKey();
    const TileMap &map() const { return _maps.at(_map); }
    // A map more: its index, -1 when there is no place for it. The place of a map taken away
    // is given again when there is no other.
    int addMap(const TileMap &tmap, const QList<QSharedPointer<PMTiles>> &archives = {});
    // a map taken away: its index stays, see TileMap::hidden
    void dropMap(int map);
    // a provider name nobody has, made of any text; those kept for the files and folders
    // that are not there now are taken too
    bool providerTaken(const QString &name) const;
    QString freeProvider(const QString &text, const QString &fallback) const;
    // why no tile of the map can be asked: a key or an address not set
    QString locked(const TileMap &map) const;
    // folder the tiles of the map are kept in: maps/<provider>/<ProviderType>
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
        qint64 fresh{}; // [ms] since epoch the data is fresh until, 0 when its source says none
    };
    struct Job
    {
        QList<Layer> layers;
    };
    QHash<quint64, Job> _jobs; // tiles asked, by uid
    // tiles drawn of their layers in a worker: asked no more, not answered yet.
    // One drawn before abort() is of what was dropped, told by the count of aborts
    QSet<quint64> _composing;
    quint32 _aborts{};

    // layer tiles on their way, with the tiles waiting for each
    QHash<quint64, QList<quint64>> _flights;
    QHash<QNetworkReply *, quint64> _replies;
    // layer tiles fetched recently, empty for none there: several tiles are drawn of one above
    struct Fetched
    {
        QByteArray data;
        qint64 fresh; // [ms] since epoch; 0 for a file or a plugin: no time it is fresh until
    };
    QCache<quint64, Fetched> _fetched;

    // Maps in PMTiles files: each file is a provider of its own, named as the file.
    // Its tiles are read from the file, with no connection too, and not kept anywhere else.
    // A folder of files is one map: a tile is of the first of its files that has it
    QHash<int, QList<QSharedPointer<PMTiles>>> _files; // by map
    QHash<QString, int> _filePaths;             // map by path
    QHash<QString, Fact *> _fileFacts;
    // the provider name a file was given is kept with its path: the same after a restart,
    // whatever other files are added or removed
    QHash<QString, QString> _fileNames; // by path
    QStringList filePaths();
    QString filesValue(const QStringList &paths) const;
    void setFilePaths(const QStringList &paths);
    bool addFile(const QString &path);
    void removeFile(const QString &path);
    // entry of a file in the menu, with its removal
    void addFileFact(const QString &path, const QString &title, const QString &status);
    // paths kept with the settings, each with the provider name it was given
    static QStringList listPaths(Fact *list, QHash<QString, QString> *names);
    static QString listValue(const QStringList &paths, const QHash<QString, QString> &names);
    // a file opened to read tiles from, none when it is no map.
    // status is what the file is, or why it is no map
    static QSharedPointer<PMTiles> openFile(const QString &path, QString *status);

    // Folders of PMTiles files: a folder is a provider, named as the folder, with one map
    // of all the files in it, as if they were one file. Where the files overlap the tile is
    // of the first by name. Files put there and taken from there later are read with no
    // restart.
    struct FolderFile
    {
        QSharedPointer<PMTiles> archive; // none: the file is no map
        QString stamp;                   // size and time of the file as it was read
        QString status;                  // what the file is, or why it is no map
    };
    struct Folder
    {
        QString provider;
        Fact *fact{};
        int map{-1};                      // -1: no file of it is a map
        QHash<QString, FolderFile> files; // by path
    };
    QHash<QString, Folder> _folders;      // by path
    QHash<QString, QString> _folderNames; // provider names, by path
    QFileSystemWatcher _watcher;
    QTimer _scanTimer; // files are read once they are written to no more
    QTimer _absentTimer; // runs while a folder is not there
    void watchAbsent();
    QStringList folderPaths();
    void setFolderPaths(const QStringList &paths);
    bool scanFolder(const QString &path);

    // Tile servers of the user: a server is a provider under the name given, with the map
    // type "map". Tiles are asked by the address given, see TileMaps::address.
    struct Server
    {
        QString name;
        QString address;
        QString over; // address of the tiles drawn over the map, may be empty
        int zoom{};
        QString credit;

        bool operator==(const Server &other) const
        {
            return name == other.name && address == other.address && over == other.over
                   && zoom == other.zoom && credit == other.credit;
        }
    };
    struct ServerFields
    {
        Fact *address;
        Fact *over;
        Fact *zoom;
        Fact *credit;
    };
    QHash<QString, int> _serverMaps;            // map by name
    QHash<QString, Fact *> _serverFacts;        // entry in the menu by name
    QHash<QString, ServerFields> _serverFields; // by name
    Fact *f_servers_name;                       // the form of a server to add
    ServerFields _serverForm;
    bool _serverShown{}; // fields are set by us, not edited
    QList<Server> servers() const;
    void setServers(const QList<Server> &list);
    static ServerFields serverFields(Fact *parent);
    static Server serverOf(const QString &name, const ServerFields &fields);
    void showServer(const Server &server, const ServerFields &fields);
    // what is wrong with a server, empty when its tiles can be asked
    static QString serverError(const Server &server);
    // the map of a server; false when the server is not one to ask
    bool serverMap(const Server &server, TileMap *tmap) const;
    void addServerFact(const Server &server);
    void serverEdited(const QString &name);
    // tiles kept of an address that is asked no more
    void removeKept(const QString &path);

    // Tiles kept on disk are held to the limit, each provider apart:
    // over it, those looked at the longest ago are removed
    QHash<QString, qint64> _written; // [bytes] by provider, since its folder was looked over
    QSet<QString> _trimming;
    void trimCache(const QString &provider);

    // the object that gave the tiles of a provider is no more: its maps are taken away
    void providerGone(const QString &provider);

    // a layer tile is there: for the tiles waiting for it
    void layerLoaded(quint64 key, const QByteArray &data, qint64 fresh = 0);

    static quint64 layerKey(quint64 uid, int layer, int up);
    static int layerMap(quint64 key);
    static int layerIndex(quint64 key);

    void request(quint64 uid);
    void ask(quint64 uid, int layer);
    void fetch(quint64 key);
    void landed(quint64 uid, int layer, const QByteArray &data, qint64 fresh = 0);
    void finish(quint64 uid);
    void done(quint64 uid, const QByteArray &data, qint64 fresh = 0);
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
    // a source of Esri that is a style of its static tiles, not an image service
    static bool esriStatic(const QString &source) { return source.startsWith("arcgis/"); }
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

    // Google asks its maps to say whose data is in view: asked of the viewport of the map
    // as the view changes, shown with the credit of the map
    double _viewN{}, _viewW{}, _viewS{}, _viewE{};
    int _viewZoom{};
    QTimer _viewportTimer;
    QPointer<QNetworkReply> _viewportReply;
    int _viewportMap{-1};    // map the copyright is of
    QString _viewportCopyright;
    void viewportReply();
    QHash<QNetworkReply *, int> _sessionReplies;
    void sessionBegin(int map);
    void sessionRefused(int map, const QString &reason);

    // everything asked of the sources is dropped, to be asked anew
    void reset();

    int requestCount() { return _jobs.size(); }

    // tile on disk
    // A tile kept is fresh for as long as its server said when it was fetched: the time is kept
    // as the modification time of the tile file. One out of date is shown all the same, with
    // no connection too, and fetched anew in the background where there is a connection.
    bool readTile(quint64 uid, QByteArray *data, bool *stale = nullptr);
    void refresh(quint64 uid);
    QSet<quint64> _refreshing;            // tiles shown out of date, being fetched anew
    QHash<quint64, qint64> _refreshTried; // [ms] since epoch, not tried again at once
    static bool network(const TileMap &map)
    {
        return (map.kind == TileMap::Address && !map.local) || map.kind == TileMap::Esri
               || map.kind == TileMap::Google;
    }
    // an image as the map view reads it: WebP and AVIF made PNG, where the system reads them.
    // Empty when the data is no image
    static QByteArray readable(const QByteArray &data);

    // Tiles are kept where the loader always kept them:
    //   maps/<provider>/<ProviderType>/<version>/<zoom>/<tile>.jpg
    // (maps/google/GoogleHybrid/...). A tile is read from any version folder there is,
    // and written to the version folder "0".
    QStringList mapVersions(int map);
    QHash<int, QStringList> _versions; // by map, as the folders are
    void saveTile(quint64 uid, const QByteArray &data, qint64 fresh);

private slots:
    void secretChanged(QString name);

    void viewportRequest();

    void pickFile();
    void syncFiles();
    void pickFolder();
    void syncFolders();
    void scanFolders();
    void addServer();
    void syncServers();
    void trimCaches();

    // answers of a plugin that gives the tiles of its maps
    void externalLoaded(quint64 key, QByteArray data);
    void externalError(quint64 key, QString reason);

    void fetched();
    void sessionReply();

public slots:
    void loadTile(quint64 uid);
    void loadCancel(quint64 uid);
    void abort();

signals:
    void tileLoaded(quint64 uid, QByteArray data);
    void tileError(quint64 uid, QString errorString);

    void requestCountChanged();

    void mapChanged(); // another map is shown, or the same one has other tiles
    // What is told about the map shown: its credits (of the place looked at, for some maps)
    // and its notice. The map and its tiles are the same: nothing is to be loaded anew.
    // Sent with mapChanged() too
    void mapInfoChanged();
    void mapsChanged();
    void visibleAreaChanged(double latN, double lonW, double latS, double lonE, int zoom);
    // tiles drawn are no longer what their source gives: to be asked anew
    void tilesChanged();
};
