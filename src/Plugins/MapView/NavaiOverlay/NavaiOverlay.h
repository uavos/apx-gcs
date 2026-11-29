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

    // NAVAI is not started from the ground while the board has no ready map.
    void lockMapCommands(const QString &group, const QJsonArray &names, bool mapReady);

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
    NavaiMapPlan *f_plan = nullptr;

    Fact *f_camLat = nullptr;
    Fact *f_camLon = nullptr;

    // est.usr.u1 of the current unit: the map download percent of the board
    QPointer<Fact> f_mapPercent;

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
