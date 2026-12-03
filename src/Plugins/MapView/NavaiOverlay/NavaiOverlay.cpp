#include "NavaiOverlay.h"
#include "NavaiHeatmap.h"
#include "NavaiZoneGrid.h"

#include <App/AppLog.h>
#include <App/AppNotify.h>
#include <Fleet/Fleet.h>
#include <Fleet/Unit.h>
#include <Nodes/NodeField.h>
#include <Nodes/NodeItem.h>
#include <Nodes/NodeTools.h>
#include <Nodes/Nodes.h>

#include <QCoreApplication>
#include <QColor>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QQmlEngine>
#include <QStandardPaths>

#include <cmath>
#include <limits>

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

    case TrajectoryCoordinatesRole:
        return item.trajectoryCoordinates;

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
        {TrajectoryCoordinatesRole, "trajectoryCoordinates"},
        {LatestRole, "latest"}
    };
}

void NavaiResultModel::addResult(
    double lat,
    double lon,
    double percent,
    double radiusMeters,
    const QString &label,
    const QVariantList &trajectoryCoordinates)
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
    item.trajectoryCoordinates = trajectoryCoordinates;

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
           tr("Navai UDP results overlay"),
           Group,
           "crosshairs-gps")
{
    qmlRegisterType<NavaiHeatmap>("Apx.Navai", 1, 0, "NavaiHeatmap");
    qmlRegisterType<NavaiZoneGrid>("Apx.Navai", 1, 0, "NavaiZoneGrid");
    f_enabled =
        new Fact(
            this,
            "enable",
            tr("Enable"),
            tr("Enable Navai UDP overlay"),
            Fact::Bool | Fact::PersistentValue,
            "link"
        );

    // The overlay is a passive local UDP receiver and is expected to work as
    // soon as the plugin is loaded.  A fresh GCS profile otherwise leaves the
    // receiver disabled, so simulators successfully send packets to port 5005
    // while nothing is listening there.
    f_enabled->setDefaultValue(true);
    f_enabled->setValue(true);

    connect(
        f_enabled,
        SIGNAL(valueChanged()),
        this,
        SLOT(updateEnabled())
    );

    // The tile grid of the NAVAI map with the DINO scores: it can cover the
    // map, so it can be hidden or made fainter; the tiles and the scores are
    // received all the same.
    f_heatmap = new Fact(this,
                         "heatmap",
                         tr("DINO heatmap"),
                         tr("Tile grid with the DINO scores"),
                         Group,
                         "grid");

    f_heatmapShow = new Fact(f_heatmap,
                             "show",
                             tr("Show"),
                             tr("Show the tile grid on the map"),
                             Fact::Bool | Fact::PersistentValue);
    f_heatmapShow->setDefaultValue(true);

    f_heatmapOpacity = new Fact(f_heatmap,
                                "opacity",
                                tr("Opacity"),
                                tr("Opacity of the tile grid"),
                                Fact::Int | Fact::PersistentValue);
    f_heatmapOpacity->setUnits("%");
    f_heatmapOpacity->setMin(5);
    f_heatmapOpacity->setMax(100);
    f_heatmapOpacity->setIncrement(5);
    f_heatmapOpacity->setDefaultValue(100);

    // 250 m tiles are readable from about zoom 8; farther out they are dots.
    f_heatmapZoom = new Fact(f_heatmap,
                             "zoom",
                             tr("Min zoom"),
                             tr("Map zoom level the tile grid appears from"),
                             Fact::Int | Fact::PersistentValue);
    f_heatmapZoom->setMin(1);
    f_heatmapZoom->setMax(20);
    f_heatmapZoom->setDefaultValue(8);

    // The optical flow track: the points are received while it is hidden.
    f_opticalTrack = new Fact(this,
                              "oflow",
                              tr("Optical flow track"),
                              tr("Show the optical flow track on the map"),
                              Fact::Bool | Fact::PersistentValue,
                              "chart-line-variant");
    f_opticalTrack->setDefaultValue(true);

    f_plan = new NavaiMapPlan(this);

    _camTimer.setSingleShot(true);
    _camTimer.setInterval(300);
    connect(&_camTimer, &QTimer::timeout, this, &NavaiOverlay::addTelemetryResult);

    _lockTimer.setInterval(5000);
    connect(&_lockTimer, &QTimer::timeout, this, &NavaiOverlay::updateMapLock);
    _lockTimer.start();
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

    for (Fact *bound : {f_mapPercent.data(), f_systemStatus.data(), f_camLat.data(), f_camLon.data()}) {
        if (bound)
            disconnect(bound, nullptr, this, nullptr);
    }
    _camTimer.stop();
    f_mapPercent = nullptr;
    f_systemStatus = nullptr;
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
    // its telemetry as est.cam.lat/lon: it is drawn without the network link
    // to the board, with the confidence (u3) and the error radius (u5).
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
            updateMapLock();
        });
        f_plan->setDownloadPercent(qRound(f_mapPercent->value().toDouble()));
    }
    f_systemStatus = factByAnyId(_mandalaFacts, {"est.usr.u2", "mandala.est.usr.u2", "usr.u2"});
    if (f_systemStatus)
        connect(f_systemStatus, &Fact::valueChanged, this, &NavaiOverlay::updateMapLock);
    updateMapLock();

    postToGcsConsole(
        QString("Mandala facts bound: total=%1 est.cam.lat=%2 key=%3 est.cam.lon=%4 key=%5")
            .arg(_mandalaFacts.size())
            .arg(f_camLat ? "OK" : "FAIL")
            .arg(latKey)
            .arg(f_camLon ? "OK" : "FAIL")
            .arg(lonKey)
    );
}

QVariantList NavaiOverlay::parseTrajectory(const QJsonArray &trajectory) const
{
    QVariantList coordinates;

    for (const QJsonValue &value : trajectory) {
        if (!value.isObject())
            continue;
        const QJsonObject point = value.toObject();
        bool okLat = false;
        bool okLon = false;
        const double lat = jsonNumber(point, {"lat", "latitude"}, &okLat);
        const double lon = jsonNumber(point, {"lon", "longitude"}, &okLon);
        const QGeoCoordinate coordinate(lat, lon);
        if (!okLat || !okLon || !coordinate.isValid())
            continue;
        coordinates.push_back(
            QVariant::fromValue(coordinate)
        );
    }

    return coordinates;
}

void NavaiOverlay::writeCameraFacts(
    double lat,
    double lon)
{
    if (f_camLat)
        f_camLat->setValue(lat);

    if (f_camLon)
        f_camLon->setValue(lon);

    postToGcsConsole(
        QString("MANDALA CAM WRITE est.cam.lat=%1 est.cam.lon=%2 bind_lat=%3 bind_lon=%4")
            .arg(lat, 0, 'f', 7)
            .arg(lon, 0, 'f', 7)
            .arg(f_camLat ? "OK" : "FAIL")
            .arg(f_camLon ? "OK" : "FAIL")
    );
}

void NavaiOverlay::updateEnabled()
{
    const bool nextActive =
        isOverlayEnabled();

    if (_active != nextActive) {
        _active = nextActive;
        emit activeChanged();
    }

    if (_active) {
        setupUdp();

        postToGcsConsole(
            QString("Navai overlay enabled, UDP port %1")
                .arg(_udpPort)
        );
    } else {
        stopUdp();

        postToGcsConsole("Navai overlay disabled");
    }
}

void NavaiOverlay::setupUdp()
{
    if (_udpSocket)
        return;

    _udpSocket =
        new QUdpSocket(this);

    _udpReady =
        _udpSocket->bind(
            QHostAddress::AnyIPv4,
            _udpPort,
            QUdpSocket::ShareAddress |
                QUdpSocket::ReuseAddressHint
        );

    if (_udpReady) {
        connect(
            _udpSocket,
            &QUdpSocket::readyRead,
            this,
            &NavaiOverlay::readUdpDatagrams
        );

        postToGcsConsole(
            QString("Navai UDP receiver started on port %1")
                .arg(_udpPort)
        );
    } else {
        _udpSocket->deleteLater();
        _udpSocket = nullptr;

        postToGcsConsole(
            QString("Navai UDP receiver failed on port %1")
                .arg(_udpPort)
        );
    }

    emit udpReadyChanged();
}

void NavaiOverlay::stopUdp()
{
    if (_udpSocket) {
        disconnect(
            _udpSocket,
            nullptr,
            this,
            nullptr
        );

        _udpSocket->close();
        _udpSocket->deleteLater();
        _udpSocket = nullptr;
    }

    const bool wasReady =
        _udpReady;

    _udpReady =
        false;

    if (wasReady)
        emit udpReadyChanged();

    _resultsModel.clear();
    _opticalSegments.clear();
    _opticalPoints = 0;
    emit opticalTrackChanged();
}

void NavaiOverlay::readUdpDatagrams()
{
    if (!_active)
        return;

    while (_udpSocket &&
           _udpSocket->hasPendingDatagrams()) {

        QByteArray data;
        data.resize(
            static_cast<int>(
                _udpSocket->pendingDatagramSize()
            )
        );

        QHostAddress sender;
        quint16 senderPort = 0;

        _udpSocket->readDatagram(
            data.data(),
            data.size(),
            &sender,
            &senderPort
        );

        handleDatagram(
            data,
            sender,
            senderPort
        );
    }
}

double NavaiOverlay::jsonNumber(
    const QJsonObject &obj,
    const QStringList &keys,
    bool *ok) const
{
    if (ok)
        *ok = false;

    for (const QString &key : keys) {
        if (!obj.contains(key))
            continue;

        const QJsonValue value =
            obj.value(key);

        if (value.isDouble()) {
            if (ok)
                *ok = true;

            return value.toDouble();
        }

        if (value.isString()) {
            bool localOk = false;

            const double number =
                value.toString().toDouble(&localOk);

            if (localOk) {
                if (ok)
                    *ok = true;

                return number;
            }
        }
    }

    return 0.0;
}

void NavaiOverlay::handleDatagram(
    const QByteArray &data,
    const QHostAddress &sender,
    quint16 senderPort)
{
    if (!_active)
        return;

    QJsonParseError error;

    const QJsonDocument doc =
        QJsonDocument::fromJson(
            data.trimmed(),
            &error
        );

    if (error.error != QJsonParseError::NoError ||
        !doc.isObject()) {

        postToGcsConsole(
            QString("Invalid Navai UDP JSON from %1:%2")
                .arg(sender.toString())
                .arg(senderPort)
        );

        return;
    }

    const QJsonObject packet = doc.object();

    if(packet.value("type").toString()=="map_status"){handleMapStatus(packet);return;}
    if(packet.value("type").toString()=="tile_grid"){handleTileGrid(packet);return;}
    if(packet.value("type").toString()=="dino_ranking"){handleDinoRanking(packet);return;}
    if(packet.value("type").toString()=="oflow"){handleOpticalFlow(packet);return;}
    QJsonObject obj = packet;

    const bool isRecognitionEnvelope =
        packet.contains("recognized") ||
        packet.contains("raster_overlay") ||
        packet.contains("checked");

    if (isRecognitionEnvelope) {
        if (!packet.value("recognized").toBool() ||
            !packet.value("raster_overlay").isObject()) {
            return;
        }

        obj = packet.value("raster_overlay").toObject();

        const QJsonObject match =
            packet.value("result").toObject();

        if (!obj.contains("percent") &&
            match.contains("inlier_percent")) {
            obj.insert(
                "percent",
                match.value("inlier_percent")
            );
        }

        if (!obj.contains("label"))
            obj.insert("label", "Navai");
    }

    bool okLat = false;
    bool okLon = false;
    bool okPercent = false;

    const double lat =
        jsonNumber(
            obj,
            {"lat", "latitude"},
            &okLat
        );

    const double lon =
        jsonNumber(
            obj,
            {"lon", "longitude"},
            &okLon
        );

    double percent =
        jsonNumber(
            obj,
            {"percent", "confidence", "probability"},
            &okPercent
        );

    // NAVAI sends the error radius of the position in metres; older packets have none.
    bool okRadius = false;
    double radiusMeters = jsonNumber(obj, {"radius_m"}, &okRadius);
    if (!okRadius || !std::isfinite(radiusMeters) || radiusMeters < 0.0)
        radiusMeters = 0.0;

    if (okPercent &&
        percent > 0.0 &&
        percent <= 1.0) {
        percent *= 100.0;
    }

    percent =
        qBound(
            0.0,
            percent,
            100.0
        );

    if (!okLat ||
        !okLon ||
        !std::isfinite(lat) ||
        !std::isfinite(lon) ||
        lat < -90.0 ||
        lat > 90.0 ||
        lon < -180.0 ||
        lon > 180.0) {

        postToGcsConsole("Invalid Navai result payload");
        return;
    }

    // the result is drawn here; the same position in the telemetry is not drawn again
    _lastUdpResultMs = QDateTime::currentMSecsSinceEpoch();

    writeCameraFacts(
        lat,
        lon
    );

    const QVariantList trajectoryCoordinates =
        parseTrajectory(packet.value("trajectory").toArray());

    const QString payloadLabel =
        obj.value("label").toString().trimmed();

    // The marker reads "95% (n)": the confidence and the method letter
    // NAVAI sends as the label, n for nadir, p for PnP.
    const QString percentText = QString::number(percent, 'f', 0);

    const QString label =
        payloadLabel.isEmpty()
            ? QString("%1%").arg(percentText)
            : QString("%1% (%2)").arg(percentText, payloadLabel);

    const QString consoleText =
        QString("%1, lat=%2 lon=%3")
            .arg(label)
            .arg(lat, 0, 'f', 7)
            .arg(lon, 0, 'f', 7);

    postToGcsConsole(consoleText);

    _resultsModel.addResult(
        lat,
        lon,
        percent,
        radiusMeters,
        label,
        trajectoryCoordinates
    );
}

void NavaiOverlay::addTelemetryResult()
{
    if (!_active || !f_camLat || !f_camLon)
        return;

    // with the network link the results come over UDP, with their trajectory
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (_lastUdpResultMs > 0 && now - _lastUdpResultMs < kUdpResultsAliveMs)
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

    _resultsModel.addResult(lat, lon, percent, radiusMeters, label, QVariantList());
}

void NavaiOverlay::handleTileGrid(const QJsonObject &packet)
{
    const int chunkCount = packet.value("chunk_count").toInt();
    const int chunkIndex = packet.value("chunk_index").toInt(-1);
    const QString revision = QString::number(packet.value("revision").toInt());
    QString mode = packet.value("mode").toString("replace");
    if (mode != "append")
        mode = "replace";
    if (chunkCount < 1 || chunkIndex < 0 || chunkIndex >= chunkCount)
        return;

    // Chunks of one grid share the revision and mode; a new revision starts over.
    if (revision != _gridRevision || mode != _gridMode) {
        _gridRevision = revision;
        _gridMode = mode;
        _gridChunks.clear();
        _gridChunkCount = chunkCount;
    }
    if (chunkCount != _gridChunkCount)
        return;
    _gridChunks[chunkIndex] = packet.value("tiles").toArray();
    if (_gridChunks.size() != chunkCount)
        return;

    QVector<NavaiTile> tiles;
    for (int chunk = 0; chunk < chunkCount; ++chunk) {
        for (const QJsonValue &value : _gridChunks[chunk]) {
            const QJsonObject item = value.toObject();
            NavaiTile tile;
            tile.id = item.value("id").toString();
            tile.latitude = item.value("latitude").toDouble();
            tile.longitude = item.value("longitude").toDouble();
            tile.sizeM = item.value("size_m").toDouble();
            if (tile.id.isEmpty() || tile.sizeM <= 0.0)
                continue;
            tiles.append(tile);
        }
    }
    _gridChunks.clear();

    if (mode == "append")
        _tileMap.merge(tiles);
    else
        _tileMap.replace(tiles);
    emit heatmapChanged();

    postToGcsConsole(
        QString("Tile grid %1: revision=%2, tiles=%3, total=%4")
            .arg(mode == "append" ? "merged" : "applied")
            .arg(revision)
            .arg(tiles.size())
            .arg(_tileMap.count())
    );
}
void NavaiOverlay::handleDinoRanking(const QJsonObject &packet)
{
    // Chunks of one ranking share the frame id; an older frame is ignored.
    const qint64 frame = packet.value("frame_id").toVariant().toLongLong();
    if (frame && frame < _rankingFrame)
        return;
    _rankingFrame = frame;

    const QJsonArray tiles = packet.value("tiles").toArray();
    QString topId;
    double topScore = -std::numeric_limits<double>::infinity();
    int applied = 0;
    for (const QJsonValue &value : tiles) {
        const QJsonObject tile = value.toObject();
        const QString id = tile.value("id").toString();
        const double score = tile.value("score").toDouble();
        if (_tileMap.setScore(id, static_cast<float>(score)))
            applied++;
        if (score > topScore) {
            topScore = score;
            topId = id;
        }
    }
    emit heatmapChanged();

    postToGcsConsole(
        tiles.isEmpty()
            ? QString("DINO ranking applied: frame=%1, tiles=0").arg(frame)
            : QString("DINO ranking applied: frame=%1, tiles=%2, known=%3, top=%4 - %5 of 1")
                  .arg(frame)
                  .arg(tiles.size())
                  .arg(applied)
                  .arg(topId)
                  .arg(topScore, 0, 'f', 3)
    );
}

void NavaiOverlay::handleOpticalFlow(const QJsonObject &packet)
{
    // "paused" means the flow is not running (low altitude), nothing to draw.
    const QString status = packet.value("status").toString();
    if (status.isEmpty() || status == "paused")
        return;

    bool okLat = false;
    bool okLon = false;
    const double lat = jsonNumber(packet, {"optical_latitude"}, &okLat);
    const double lon = jsonNumber(packet, {"optical_longitude"}, &okLon);
    const QGeoCoordinate coordinate(lat, lon);
    if (!okLat || !okLon || !coordinate.isValid())
        return;

    // "first" is the first frame of a new flow chain: the line starts over.
    if (status == "first" || _opticalSegments.isEmpty())
        _opticalSegments.append(QList<QGeoCoordinate>());

    _opticalSegments.last().append(coordinate);
    _opticalPoints++;

    // Forget the oldest points so a long flight does not grow the line forever.
    while (_opticalPoints > kMaxOpticalPoints && !_opticalSegments.isEmpty()) {
        QList<QGeoCoordinate> &oldest = _opticalSegments.first();
        if (!oldest.isEmpty()) {
            oldest.removeFirst();
            _opticalPoints--;
        }
        if (oldest.isEmpty())
            _opticalSegments.removeFirst();
    }

    emit opticalTrackChanged();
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

void NavaiOverlay::handleMapStatus(const QJsonObject &packet)
{
    // {"type":"map_status","state":"building","tiles_done":120,"tiles_total":400,
    //  "text":"scale_250m","node":"navai","needs_map":["start","restart"]}
    f_plan->setBoardStatus(packet.value("state").toString(),
                           packet.value("tiles_done").toVariant().toLongLong(),
                           packet.value("tiles_total").toVariant().toLongLong(),
                           packet.value("text").toString());

    // the board names the commands that start NAVAI
    const QString group = packet.value("node").toString();
    QStringList names;
    for (const QJsonValue &name : packet.value("needs_map").toArray())
        names.append(name.toString());
    if (!group.isEmpty() && !names.isEmpty()) {
        _lockGroup = group;
        _lockNames = names;
    }

    _udpMapReady = f_plan->mapReady();
    _udpMapStatusMs = QDateTime::currentMSecsSinceEpoch();
    updateMapLock();
}

void NavaiOverlay::updateMapLock()
{
    // The telemetry: the map is being downloaded (u1 above zero, or the
    // status "map download"), or its download failed (status 10).
    const int percent = f_mapPercent ? qRound(f_mapPercent->value().toDouble()) : 0;
    const int status = f_systemStatus ? qRound(f_systemStatus->value().toDouble()) : 0;
    const bool telemetryBusy = percent > 0 || status == 1 || status == 10;

    // The network: the last map_status packet, while it is fresh.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool udpFresh = _udpMapStatusMs > 0 && now - _udpMapStatusMs < kUdpMapStatusAliveMs;
    const bool udpBusy = udpFresh && !_udpMapReady;

    lockMapCommands(_lockGroup, _lockNames, !(telemetryBusy || udpBusy));
}

void NavaiOverlay::lockMapCommands(const QString &group, const QStringList &names, bool mapReady)
{
    // The commands of NAVAI are declared by the node of the companion
    // computer: Nodes > node > Commands > <group>. The board refuses them
    // itself while its map is not ready; here they are greyed out as well.
    // The packet comes every few seconds, so commands declared again after a
    // nodes sync are locked again.
    if (!_unit || !_unit->f_nodes || group.isEmpty())
        return;

    for (NodeItem *node : _unit->f_nodes->nodes()) {
        if (!node->tools || !node->tools->f_usr)
            continue;
        Fact *commands = node->tools->f_usr->child(group);
        if (!commands)
            continue;
        for (const QString &name : names) {
            Fact *command = commands->child(name);
            if (command)
                command->setEnabled(mapReady);
        }
    }
}

QVariantList NavaiOverlay::opticalTrack() const
{
    QVariantList segments;
    for (const QList<QGeoCoordinate> &segment : _opticalSegments) {
        QVariantList points;
        for (const QGeoCoordinate &coordinate : segment)
            points.append(QVariant::fromValue(coordinate));
        segments.append(QVariant(points));
    }
    return segments;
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
