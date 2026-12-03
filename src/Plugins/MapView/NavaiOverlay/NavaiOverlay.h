#pragma once

#include <Fact/Fact.h>

#include <QAbstractListModel>
#include <QGeoCoordinate>
#include <QHash>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QTimer>
#include <QUdpSocket>
#include <QtCore>

#include "NavaiMapPlan.h"
#include "NavaiTileMap.h"

class Unit;
class NodeItem;
class NavaiResultModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Roles {
        LatitudeRole = Qt::UserRole + 1,
        LongitudeRole,
        PercentRole,
        RadiusMetersRole,
        LabelRole,
        ItemOpacityRole,
        TrajectoryCoordinatesRole,
        LatestRole
    };

    explicit NavaiResultModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant data(
        const QModelIndex &index,
        int role = Qt::DisplayRole
    ) const override;

    QHash<int, QByteArray> roleNames() const override;

    void addResult(
        double lat,
        double lon,
        double percent,
        double radiusMeters,
        const QString &label,
        const QVariantList &trajectoryCoordinates
    );

    Q_INVOKABLE void clear();

private slots:
    void updateFade();

private:
    struct Result
    {
        double lat = 0.0;
        double lon = 0.0;
        double percent = 0.0;
        double radiusMeters = 0.0; // error radius around the position, 0 = unknown
        double opacity = 0.0;
        double targetOpacity = 1.0;
        QString label;
        QVariantList trajectoryCoordinates;
    };

    void startFadeTimer();

    // The map keeps the last results only; the rest is in the telemetry.
    static constexpr int kMaxResults = 50;

    QVector<Result> _items;

    QTimer _fadeTimer;
    qint64 _lastFadeMs = 0;

    int _fadeDurationMs = 1800;
};

class NavaiOverlay : public Fact
{
    Q_OBJECT

    Q_PROPERTY(QAbstractListModel *resultsModel READ resultsModel CONSTANT)
    Q_PROPERTY(int tileCount READ tileCount NOTIFY heatmapChanged)
    Q_PROPERTY(int scoredTileCount READ scoredTileCount NOTIFY heatmapChanged)
    Q_PROPERTY(Fact *enableFact READ enableFact CONSTANT)
    Q_PROPERTY(Fact *heatmapShowFact READ heatmapShowFact CONSTANT)
    Q_PROPERTY(Fact *heatmapOpacityFact READ heatmapOpacityFact CONSTANT)
    Q_PROPERTY(Fact *heatmapZoomFact READ heatmapZoomFact CONSTANT)
    Q_PROPERTY(Fact *opticalTrackFact READ opticalTrackFact CONSTANT)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool udpReady READ udpReady NOTIFY udpReadyChanged)
    Q_PROPERTY(quint16 udpPort READ udpPort CONSTANT)
    Q_PROPERTY(QVariantList opticalTrack READ opticalTrack NOTIFY opticalTrackChanged)
    Q_PROPERTY(NavaiMapPlan *mapPlan READ mapPlan CONSTANT)

public:
    explicit NavaiOverlay(Fact *parent = nullptr);
    ~NavaiOverlay() override = default;

    QAbstractListModel *resultsModel()
    {
        return &_resultsModel;
    }
    // The copy of the NAVAI map with the scores, read by NavaiHeatmap when it paints.
    const NavaiTileMap &tileMap() const { return _tileMap; }
    int tileCount() const { return _tileMap.count(); }
    int scoredTileCount() const { return _tileMap.scoredCount(); }

    Fact *enableFact() const
    {
        return f_enabled;
    }

    // The tile grid with the DINO scores: shown or not, its opacity in
    // percent and the map zoom it appears from.
    Fact *heatmapShowFact() const { return f_heatmapShow; }
    Fact *heatmapOpacityFact() const { return f_heatmapOpacity; }
    Fact *heatmapZoomFact() const { return f_heatmapZoom; }
    // Show the optical flow track on the map.
    Fact *opticalTrackFact() const { return f_opticalTrack; }

    bool active() const
    {
        return _active;
    }

    bool udpReady() const
    {
        return _udpReady;
    }

    quint16 udpPort() const
    {
        return _udpPort;
    }
    // The zone and settings of a map to build on board.
    NavaiMapPlan *mapPlan() const { return f_plan; }
    // The optical flow track: one list of coordinates per flow chain.
    QVariantList opticalTrack() const;

signals:
    void activeChanged();
    void udpReadyChanged();
    void heatmapChanged();
    void opticalTrackChanged();

private slots:
    void readUdpDatagrams();
    void updateEnabled();

    void bindUnit(Unit *unit);

    // "Download" of the map plan: the zone goes to the board as parameters of its node.
    void sendPlanToNode();

    // A recognized position came in the telemetry of the autopilot.
    void addTelemetryResult();

private:
    QString uiDir() const;

    void setupUdp();
    void stopUdp();

    bool isOverlayEnabled() const;

    void handleDatagram(
        const QByteArray &data,
        const QHostAddress &sender,
        quint16 senderPort
    );
    void handleTileGrid(const QJsonObject &);
    void handleDinoRanking(const QJsonObject &);
    void handleOpticalFlow(const QJsonObject &);
    void handleMapStatus(const QJsonObject &);

    // The node of the companion computer: the one that declares the map parameters of NAVAI.
    NodeItem *navaiNode() const;

    // NAVAI is not started from the ground while the board has no ready map:
    // its start commands in the nodes tree are greyed out. The board says so
    // in the telemetry (est.usr.u1, u2) and, with the network link, in
    // map_status packets; either is enough.
    void updateMapLock();
    void lockMapCommands(const QString &group, const QStringList &names, bool mapReady);

    double jsonNumber(
        const QJsonObject &obj,
        const QStringList &keys,
        bool *ok
    ) const;

    void writeCameraFacts(
        double lat,
        double lon
    );

    void postToGcsConsole(const QString &text);

    QVariantList parseTrajectory(const QJsonArray &trajectory) const;

    Fact *f_enabled = nullptr;
    Fact *f_heatmap = nullptr;
    Fact *f_heatmapShow = nullptr;
    Fact *f_heatmapOpacity = nullptr;
    Fact *f_heatmapZoom = nullptr;
    Fact *f_opticalTrack = nullptr;
    NavaiMapPlan *f_plan = nullptr;

    // est.cam.lat/lon of the current unit: the position NAVAI recognized
    // and sent to the autopilot, back in its telemetry
    QPointer<Fact> f_camLat;
    QPointer<Fact> f_camLon;

    // The user values NAVAI publishes through the autopilot (navai:
    // pipelines/node/usr.py): u1 the map download percent, u3 the confidence
    // of the last recognition in percent, u5 its error in metres.
    QPointer<Fact> f_mapPercent;
    QPointer<Fact> f_systemStatus; // u2: 1 the map is downloaded, 10 the download failed
    QPointer<Fact> f_resultPercent;
    QPointer<Fact> f_resultError;

    // The latitude and the longitude come as two values: the result is taken
    // when both have arrived.
    QTimer _camTimer;
    // When a result last came over UDP; while they come, the same results
    // are not drawn a second time from the telemetry.
    qint64 _lastUdpResultMs = 0;
    static constexpr qint64 kUdpResultsAliveMs = 70000;

    // The commands that start NAVAI in the node of the board; a map_status
    // packet names them, these are the ones of navai's node-config.json.
    QString _lockGroup = QStringLiteral("navai");
    QStringList _lockNames = {QStringLiteral("start"), QStringLiteral("restart")};
    // What the last map_status packet said and when: an old packet says nothing.
    bool _udpMapReady = true;
    qint64 _udpMapStatusMs = 0;
    static constexpr qint64 kUdpMapStatusAliveMs = 15000;
    // Commands declared again after a nodes sync are locked again.
    QTimer _lockTimer;

    QHash<QString, Fact *> _mandalaFacts;

    Unit *_unit = nullptr;

    NavaiResultModel _resultsModel;
    NavaiTileMap _tileMap;
    QHash<int, QJsonArray> _gridChunks;

    QVector<QList<QGeoCoordinate>> _opticalSegments;
    int _opticalPoints = 0;
    static constexpr int kMaxOpticalPoints = 3000;
    int _gridChunkCount = 0;
    qint64 _rankingFrame = 0;
    QString _gridRevision;
    QString _gridMode;

    QUdpSocket *_udpSocket = nullptr;

    bool _active = false;
    bool _udpReady = false;

    quint16 _udpPort = 5005;
};
