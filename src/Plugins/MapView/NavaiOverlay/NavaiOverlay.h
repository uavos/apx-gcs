#pragma once

#include <Fact/Fact.h>

#include <QAbstractListModel>
#include <QGeoCoordinate>
#include <QHash>
#include <QPointer>
#include <QTimer>
#include <QtCore>

#include "NavaiMapPlan.h"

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
        const QString &label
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
    };

    void startFadeTimer();

    // The map keeps the last results only; the rest is in the telemetry.
    static constexpr int kMaxResults = 50;

    QVector<Result> _items;

    QTimer _fadeTimer;
    qint64 _lastFadeMs = 0;

    int _fadeDurationMs = 1800;
};

// The NAVAI layer of the map. Everything it shows comes through the
// autopilot: the recognized position (est.cam.lat/lon) with its confidence
// and error radius (est.usr.u3, u5) and the map download percent (est.usr.u1)
// from the telemetry, the map plan to the board as parameters of its node.
// There is no network link to the board here, and the plugin does not touch
// the commands of the nodes.
class NavaiOverlay : public Fact
{
    Q_OBJECT

    Q_PROPERTY(QAbstractListModel *resultsModel READ resultsModel CONSTANT)
    Q_PROPERTY(Fact *enableFact READ enableFact CONSTANT)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(NavaiMapPlan *mapPlan READ mapPlan CONSTANT)

public:
    explicit NavaiOverlay(Fact *parent = nullptr);
    ~NavaiOverlay() override = default;

    QAbstractListModel *resultsModel()
    {
        return &_resultsModel;
    }

    Fact *enableFact() const
    {
        return f_enabled;
    }

    bool active() const
    {
        return _active;
    }

    // The zone and settings of a map to build on board.
    NavaiMapPlan *mapPlan() const { return f_plan; }

signals:
    void activeChanged();

private slots:
    void updateEnabled();

    void bindUnit(Unit *unit);

    // "Download" of the map plan: the zone goes to the board as parameters of its node.
    void sendPlanToNode();

    // A recognized position came in the telemetry of the autopilot.
    void addTelemetryResult();

private:
    QString uiDir() const;

    bool isOverlayEnabled() const;

    // The node of the companion computer: the one that declares the map parameters of NAVAI.
    NodeItem *navaiNode() const;

    void postToGcsConsole(const QString &text);

    Fact *f_enabled = nullptr;
    NavaiMapPlan *f_plan = nullptr;

    // est.cam.lat/lon of the current unit: the position NAVAI recognized
    // and sent to the autopilot, back in its telemetry
    QPointer<Fact> f_camLat;
    QPointer<Fact> f_camLon;

    // The user values NAVAI publishes through the autopilot (navai:
    // pipelines/node/usr.py): u1 the map download percent, u3 the confidence
    // of the last recognition in percent, u5 its error in metres.
    QPointer<Fact> f_mapPercent;
    QPointer<Fact> f_resultPercent;
    QPointer<Fact> f_resultError;

    // The latitude and the longitude come as two values: the result is taken
    // when both have arrived.
    QTimer _camTimer;

    QHash<QString, Fact *> _mandalaFacts;

    Unit *_unit = nullptr;

    NavaiResultModel _resultsModel;

    bool _active = false;
};
