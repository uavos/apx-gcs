#include "NavaiOverlay.h"
#include "NavaiZoneGrid.h"

#include <App/AppLog.h>
#include <App/AppNotify.h>
#include <Fleet/Fleet.h>
#include <Fleet/Unit.h>
#include <Nodes/NodeField.h>
#include <Nodes/NodeItem.h>
#include <Nodes/Nodes.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QQmlEngine>
#include <QStandardPaths>

namespace {

QString cleanId(QString id)
{
    id = id.trimmed();

    while (id.contains(QStringLiteral(".."))) {
        id.replace(QStringLiteral(".."), QStringLiteral("."));
    }

    if (id.startsWith(QLatin1Char('.')))
        id.remove(0, 1);

    if (id.endsWith(QLatin1Char('.')))
        id.chop(1);

    return id;
}

void insertFact(
    QHash<QString, Fact *> &facts,
    const QString &id,
    Fact *fact)
{
    const QString key =
        cleanId(id);

    if (!fact || key.isEmpty())
        return;

    facts.insert(key, fact);
}

void collectFactTree(
    QHash<QString, Fact *> &facts,
    Fact *fact,
    const QString &prefix = QString(),
    int depth = 0)
{
    if (!fact || depth > 64)
        return;

    const QString name =
        fact->name().trimmed();

    const QString id =
        name.isEmpty()
            ? cleanId(prefix)
            : cleanId(prefix.isEmpty()
                          ? name
                          : prefix + QLatin1Char('.') + name);

    const auto children =
        fact->facts();

    if (children.isEmpty()) {
        QString key =
            id;

        if (key.isEmpty())
            key = cleanId(fact->titlePath(QLatin1Char('.')));

        insertFact(
            facts,
            key,
            fact
        );

        return;
    }

    for (Fact *child : children) {
        collectFactTree(
            facts,
            child,
            id,
            depth + 1
        );
    }
}

Fact *factByAnyId(
    const QHash<QString, Fact *> &facts,
    const QStringList &ids,
    QString *matchedId = nullptr)
{
    for (const QString &id : ids) {
        const QString key =
            cleanId(id);

        if (facts.contains(key)) {
            if (matchedId)
                *matchedId = key;

            return facts.value(key);
        }
    }

    for (const QString &id : ids) {
        const QString key =
            cleanId(id);

        const QString suffix =
            QStringLiteral(".") + key;

        for (auto it = facts.constBegin(); it != facts.constEnd(); ++it) {
            if (it.key().endsWith(suffix)) {
                if (matchedId)
                    *matchedId = it.key();

                return it.value();
            }
        }
    }

    return nullptr;
}

} // namespace

// ======================= MODEL =======================

NavaiResultModel::NavaiResultModel(QObject *parent)
    : QAbstractListModel(parent)
{
    _fadeTimer.setInterval(50);
    _fadeTimer.setTimerType(Qt::CoarseTimer);

    connect(
        &_fadeTimer,
        &QTimer::timeout,
        this,
        &NavaiResultModel::updateFade
    );
}

int NavaiResultModel::rowCount(
    const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return _items.size();
}

QVariant NavaiResultModel::data(
    const QModelIndex &index,
    int role) const
{
    if (!index.isValid())
        return {};

    const int row =
        index.row();

    if (row < 0 || row >= _items.size())
        return {};

    const Result &item =
        _items.at(row);

    switch (role) {
    case LatitudeRole:
        return item.lat;

    case LongitudeRole:
        return item.lon;

    case PercentRole:
        return item.percent;

    case RadiusMetersRole:
        return item.radiusMeters;

    case LabelRole:
        return item.label;

    case ItemOpacityRole:
        return item.opacity;

    case LatestRole:
        return row == _items.size() - 1;

    default:
        return {};
    }
}

QHash<int, QByteArray> NavaiResultModel::roleNames() const
{
    return {
        {LatitudeRole, "latitude"},
        {LongitudeRole, "longitude"},
        {PercentRole, "percent"},
        {RadiusMetersRole, "radiusMeters"},
        {LabelRole, "label"},
        {ItemOpacityRole, "itemOpacity"},
        {LatestRole, "latest"}
    };
}

void NavaiResultModel::addResult(
    double lat,
    double lon,
    double percent,
    double radiusMeters,
    const QString &label)
{
    for (Result &oldItem : _items)
        oldItem.targetOpacity = 0.35;

    Result item;
    item.lat = lat;
    item.lon = lon;
    item.percent = percent;
    item.radiusMeters = radiusMeters;
    item.opacity = 0.0;
    item.targetOpacity = 1.0;
    item.label = label;

    const int row =
        _items.size();

    beginInsertRows(QModelIndex(), row, row);
    _items.push_back(item);
    endInsertRows();

    if (row > 0) {
        emit dataChanged(
            index(row - 1, 0),
            index(row - 1, 0),
            {LatestRole}
        );
    }

    while (_items.size() > kMaxResults) {
        beginRemoveRows(QModelIndex(), 0, 0);
        _items.removeFirst();
        endRemoveRows();
    }

    startFadeTimer();
}

void NavaiResultModel::clear()
{
    beginResetModel();
    _items.clear();
    endResetModel();

    _fadeTimer.stop();
    _lastFadeMs = 0;
}

void NavaiResultModel::startFadeTimer()
{
    _lastFadeMs =
        QDateTime::currentMSecsSinceEpoch();

    if (!_fadeTimer.isActive())
        _fadeTimer.start();
}

void NavaiResultModel::updateFade()
{
    if (_items.isEmpty()) {
        _fadeTimer.stop();
        return;
    }

    const qint64 now =
        QDateTime::currentMSecsSinceEpoch();

    const qint64 dtMs =
        _lastFadeMs > 0
            ? now - _lastFadeMs
            : _fadeTimer.interval();

    _lastFadeMs = now;

    const double step =
        qBound(
            0.01,
            static_cast<double>(dtMs) /
                static_cast<double>(_fadeDurationMs),
            1.0
        );

    bool hasActiveAnimation = false;

    for (int i = 0; i < _items.size(); ++i) {
        Result &item =
            _items[i];

        if (item.opacity < item.targetOpacity) {
            item.opacity =
                qMin(
                    item.targetOpacity,
                    item.opacity + step
                );

            hasActiveAnimation = true;
        } else if (item.opacity > item.targetOpacity) {
            item.opacity =
                qMax(
                    item.targetOpacity,
                    item.opacity - step
                );

            hasActiveAnimation = true;
        }
    }

    if (!_items.isEmpty()) {
        emit dataChanged(
            index(0, 0),
            index(_items.size() - 1, 0),
            {ItemOpacityRole}
        );
    }

    for (int i = _items.size() - 1; i >= 0; --i) {
        const Result &item =
            _items.at(i);

        if (item.targetOpacity <= 0.0 &&
            item.opacity <= 0.001) {

            beginRemoveRows(QModelIndex(), i, i);
            _items.removeAt(i);
            endRemoveRows();
        }
    }

    if (!hasActiveAnimation)
        _fadeTimer.stop();
}

// ======================= PLUGIN =======================

NavaiOverlay::NavaiOverlay(Fact *parent)
    : Fact(parent,
           "navai",
           tr("Navai"),
           tr("NAVAI results from the telemetry and the map plan"),
           Group,
           "crosshairs-gps")
{
    qmlRegisterType<NavaiZoneGrid>("Apx.Navai", 1, 0, "NavaiZoneGrid");
    f_enabled =
        new Fact(
            this,
            "enable",
            tr("Enable"),
            tr("Show the positions NAVAI recognized on the map"),
            Fact::Bool | Fact::PersistentValue,
            "link"
        );

    f_enabled->setDefaultValue(true);
    f_enabled->setValue(true);

    connect(
        f_enabled,
        SIGNAL(valueChanged()),
        this,
        SLOT(updateEnabled())
    );

    f_plan = new NavaiMapPlan(this);

    _camTimer.setSingleShot(true);
    _camTimer.setInterval(300);
    connect(&_camTimer, &QTimer::timeout, this, &NavaiOverlay::addTelemetryResult);

    connect(f_plan, &NavaiMapPlan::sendRequested, this, &NavaiOverlay::sendPlanToNode);

    if (Fleet::instance()) {
        connect(
            Fleet::instance(),
            &Fleet::unitSelected,
            this,
            &NavaiOverlay::bindUnit
        );

        bindUnit(Fleet::instance()->current());
    } else {
        postToGcsConsole("Fleet instance not available");
    }

    const QString mapPluginPath =
        uiDir() + "/NavaiMapPlugin.qml";

    if (QFileInfo::exists(mapPluginPath)) {
        loadQml(mapPluginPath);
    } else {
        qWarning().noquote()
            << "[NAVAI] UI file not found:"
            << mapPluginPath;
    }

    updateEnabled();
}

QString NavaiOverlay::uiDir() const
{
    const QString appDir =
        QCoreApplication::applicationDirPath();

    const QString docs =
        QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation
        );

    const QStringList candidates = {
        appDir + "/../plugins/navai-overlay-ui",
        appDir + "/navai-overlay-ui",
        appDir + "/../share/gcs/plugins/navai-overlay-ui",
        docs + "/UAVOS/Plugins/navai-overlay-ui"
    };

    for (const QString &path : candidates) {
        if (QDir(path).exists())
            return path;
    }

    return candidates.first();
}

bool NavaiOverlay::isOverlayEnabled() const
{
    return f_enabled &&
           f_enabled->value().toBool();
}

void NavaiOverlay::bindUnit(Unit *unit)
{
    if (_unit)
        disconnect(_unit, nullptr, this, nullptr);

    for (Fact *bound : {f_mapPercent.data(), f_camLat.data(), f_camLon.data()}) {
        if (bound)
            disconnect(bound, nullptr, this, nullptr);
    }
    _camTimer.stop();
    f_mapPercent = nullptr;
    f_resultPercent = nullptr;
    f_resultError = nullptr;
    f_plan->setDownloadPercent(0);

    _unit = unit;
    _mandalaFacts.clear();
    f_camLat = nullptr;
    f_camLon = nullptr;

    if (!unit) {
        postToGcsConsole("Unit bind failed: no current unit");
        return;
    }

    if (!unit->f_mandala) {
        postToGcsConsole("Mandala bind failed: no current unit mandala");
        return;
    }

    collectFactTree(
        _mandalaFacts,
        unit->f_mandala,
        QString()
    );

    QString latKey;
    QString lonKey;

    f_camLat =
        factByAnyId(
            _mandalaFacts,
            {
                "est.cam.lat",
                "est.nav.cam.lat",
                "mandala.est.cam.lat",
                "mandala.est.nav.cam.lat",
                "cam.lat"
            },
            &latKey
        );

    f_camLon =
        factByAnyId(
            _mandalaFacts,
            {
                "est.cam.lon",
                "est.nav.cam.lon",
                "mandala.est.cam.lon",
                "mandala.est.nav.cam.lon",
                "cam.lon"
            },
            &lonKey
        );

    // A position NAVAI recognized is sent to the autopilot and comes back in
    // its telemetry as est.cam.lat/lon: it is drawn with the confidence (u3)
    // and the error radius (u5).
    f_resultPercent = factByAnyId(_mandalaFacts, {"est.usr.u3", "mandala.est.usr.u3", "usr.u3"});
    f_resultError = factByAnyId(_mandalaFacts, {"est.usr.u5", "mandala.est.usr.u5", "usr.u5"});
    for (Fact *coordinate : {f_camLat.data(), f_camLon.data()}) {
        if (coordinate)
            connect(coordinate, &Fact::valueChanged, this, [this]() { _camTimer.start(); });
    }

    // The state of NAVAI comes in the telemetry of the autopilot as user
    // values (navai: pipelines/node/usr.py); u1 is the map download percent.
    f_mapPercent = factByAnyId(_mandalaFacts, {"est.usr.u1", "mandala.est.usr.u1", "usr.u1"});
    if (f_mapPercent) {
        connect(f_mapPercent, &Fact::valueChanged, this, [this]() {
            f_plan->setDownloadPercent(qRound(f_mapPercent->value().toDouble()));
        });
        f_plan->setDownloadPercent(qRound(f_mapPercent->value().toDouble()));
    }

    postToGcsConsole(
        QString("Mandala facts bound: total=%1 est.cam.lat=%2 key=%3 est.cam.lon=%4 key=%5")
            .arg(_mandalaFacts.size())
            .arg(f_camLat ? "OK" : "FAIL")
            .arg(latKey)
            .arg(f_camLon ? "OK" : "FAIL")
            .arg(lonKey)
    );
}

void NavaiOverlay::updateEnabled()
{
    const bool nextActive =
        isOverlayEnabled();

    if (_active == nextActive)
        return;

    _active = nextActive;
    emit activeChanged();

    if (!_active)
        _resultsModel.clear();

    postToGcsConsole(_active ? "Navai overlay enabled" : "Navai overlay disabled");
}

void NavaiOverlay::addTelemetryResult()
{
    if (!_active || !f_camLat || !f_camLon)
        return;

    const double lat = f_camLat->value().toDouble();
    const double lon = f_camLon->value().toDouble();
    const QGeoCoordinate coordinate(lat, lon);
    // zeros are a unit that has no recognized position yet
    if (!coordinate.isValid() || (qFuzzyIsNull(lat) && qFuzzyIsNull(lon)))
        return;

    const double percent = f_resultPercent
                               ? qBound(0.0, f_resultPercent->value().toDouble(), 100.0)
                               : 0.0;
    const double radiusMeters = f_resultError ? qMax(0.0, f_resultError->value().toDouble()) : 0.0;
    const QString label = QString("%1%").arg(percent, 0, 'f', 0);

    postToGcsConsole(QString("%1 from telemetry, lat=%2 lon=%3 radius=%4 m")
                         .arg(label)
                         .arg(lat, 0, 'f', 7)
                         .arg(lon, 0, 'f', 7)
                         .arg(radiusMeters, 0, 'f', 0));

    _resultsModel.addResult(lat, lon, percent, radiusMeters, label);
}

namespace {

// The map parameters of NAVAI in the node of the companion computer, as
// navai's node-config.json declares them: the group "map" of the application.
const char *const kMapGroup = ".map.";

// A parameter of the map group by its name: "points", "lat", ...
NodeField *mapField(NodeItem *node, const QString &name)
{
    const QString suffix = QString::fromLatin1(kMapGroup) + name;
    for (NodeField *field : node->fields()) {
        if (field->fpath().endsWith(suffix))
            return field;
    }
    return nullptr;
}

} // namespace

NodeItem *NavaiOverlay::navaiNode() const
{
    if (!_unit || !_unit->f_nodes)
        return nullptr;
    for (NodeItem *node : _unit->f_nodes->nodes()) {
        if (mapField(node, "revision") && mapField(node, "lat") && mapField(node, "lon"))
            return node;
    }
    return nullptr;
}

void NavaiOverlay::sendPlanToNode()
{
    // The plan goes through the autopilot: the zone, the altitudes, the FOV
    // and the overlap are written into the parameters of the node and its
    // revision is raised. The NAVAI agent on the board sees the new revision
    // and downloads the map (navai: pipelines/node/map_download.py).
    NodeItem *node = navaiNode();
    if (!node || !node->valid()) {
        apxMsgW() << tr("NAVAI node is not in the nodes of the unit: sync the nodes and check that the board is on");
        return;
    }

    NodeField *revision = mapField(node, "revision");
    NodeField *points = mapField(node, "points");
    NodeField *latitudes = mapField(node, "lat");
    NodeField *longitudes = mapField(node, "lon");
    NodeField *scales = mapField(node, "scales");
    NodeField *fov = mapField(node, "fov");
    NodeField *overlap = mapField(node, "overlap");
    if (!points || !scales || !fov || !overlap) {
        apxMsgW() << tr("NAVAI node has no map parameters: update node-config.json on the board");
        return;
    }

    const QList<QGeoCoordinate> zone = f_plan->zone();
    const QList<double> altitudes = f_plan->altitudes();
    if (zone.size() > latitudes->size() || zone.size() > longitudes->size()
        || altitudes.size() > scales->size()) {
        apxMsgW() << tr("Map plan does not fit the parameters of the NAVAI node");
        return;
    }

    // the places of the arrays that are not used are cleared
    for (int i = 0; i < latitudes->size(); ++i) {
        const bool used = i < zone.size();
        // degrees as they are: south and west are negative numbers
        latitudes->child(i)->setValue(used ? zone.at(i).latitude() : 0.0);
        longitudes->child(i)->setValue(used ? zone.at(i).longitude() : 0.0);
    }
    for (int i = 0; i < scales->size(); ++i)
        scales->child(i)->setValue(i < altitudes.size() ? qRound(altitudes.at(i)) : 0);
    points->setValue(zone.size());
    fov->setValue(f_plan->fovDeg());
    overlap->setValue(f_plan->overlap());

    // a new revision is what tells the board to build: never the same twice, never zero
    const uint next = revision->value().toUInt() % 65535u + 1u;
    revision->setValue(next);

    node->upload();
    apxMsg() << tr("Map plan is written to the NAVAI node: %1 vertices, %2 scales, revision %3")
                    .arg(zone.size())
                    .arg(altitudes.size())
                    .arg(next);
}

void NavaiOverlay::postToGcsConsole(const QString &text)
{
    const QString trimmed =
        text.trimmed();

    if (trimmed.isEmpty())
        return;

    const QString logDir =
        QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation
        ) + "/UAVOS/Logs";

    QDir().mkpath(logDir);

    QFile file(logDir + "/navai-overlay.log");

    if (!file.open(QIODevice::WriteOnly |
                   QIODevice::Append |
                   QIODevice::Text)) {
        return;
    }

    const QString line =
        QString("[%1] [NAVAI] %2\n")
            .arg(
                QDateTime::currentDateTime()
                    .toString("yyyy-MM-dd HH:mm:ss.zzz")
            )
            .arg(trimmed);

    file.write(line.toUtf8());
    file.close();
}
