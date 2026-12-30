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
#include "Weather.h"

#include <App/App.h>
#include <App/AppRoot.h>
#include <Fleet/Fleet.h>
#include <Fleet/Unit.h>
#include <Mission/MissionGroup.h>
#include <Mission/UnitMission.h>
#include <Mission/Waypoint.h>

#include <cmath>

static constexpr double forecast_grid_m = 10000; // forecast points spacing along the route
static constexpr int nodes_max = 40;             // locations per request
static constexpr double forecast_far_m = 3 * forecast_grid_m; // a forecast place farther is not of the route
static constexpr int rebuild_delay_ms = 500;
static constexpr int compute_delay_ms = 100;
static constexpr int forecast_period_ms = 60 * 60 * 1000;
static constexpr int forecast_retry_ms = 60 * 1000;
static constexpr int forecast_retry_slack_ms = 5000; // a timer may fire this much before its time
static constexpr int forecast_days = 3;
static constexpr int departure_max_h = 36;

static constexpr double airspeed_default = 22; // as the mission planner takes for its times
static constexpr double precip_warn_mmh = 0.1;

// precipitation over the map: a grid of places over the route area with the margins
static constexpr int rain_grid = 7;                // places per side
static constexpr double rain_margin = 0.3;         // part of the route extent
static constexpr double rain_margin_min_m = 15000; // and at least this much
static constexpr double rain_keep = 0.3;           // part of the margins a route edit may take
static constexpr int rain_picture = 56;            // values per side of the picture

// Open-Meteo forecast, several locations per request, no key
static const char *api_url = "https://api.open-meteo.com/v1/forecast";

// Weather

Weather::Weather(Fact *parent)
    : Fact(parent, QString(PLUGIN_NAME).toLower(), tr("Weather"), tr("Weather along the route"), Group)
{
    setIcon("weather-windy");

    f_enabled = new Fact(this,
                         "use",
                         tr("Enabled"),
                         tr("Request the weather forecast along the mission route"),
                         Bool | PersistentValue,
                         "power");
    f_enabled->setDefaultValue(false);

    f_layer = new Fact(this,
                       "layer",
                       tr("Layer"),
                       tr("What is shown: wind, clouds, temperature or precipitation"),
                       Enum | PersistentValue,
                       "layers");
    f_layer->setEnumStrings(QMetaEnum::fromType<Layer>());
    f_layer->setDefaultValue(0);

    f_airspeed = new Fact(this,
                          "airspeed",
                          tr("Airspeed"),
                          tr("Cruise indicated airspeed for the navigation computation"),
                          Float | PersistentValue,
                          "speedometer");
    f_airspeed->setUnits("m/s");
    f_airspeed->setPrecision(1);
    f_airspeed->setMin(1);
    f_airspeed->setMax(200);
    f_airspeed->setDefaultValue(airspeed_default);

    f_departure = new Fact(this,
                           "departure",
                           tr("Departure"),
                           tr("Start of the flight, hours from now"),
                           Int,
                           "clock-outline");
    f_departure->setUnits("h");
    f_departure->setMin(0);
    f_departure->setMax(departure_max_h);
    f_departure->setDefaultValue(0);

    _points = new WeatherModel(this);

    _rebuildTimer.setSingleShot(true);
    _rebuildTimer.setInterval(rebuild_delay_ms);
    connect(&_rebuildTimer, &QTimer::timeout, this, &Weather::rebuild);

    _computeTimer.setSingleShot(true);
    _computeTimer.setInterval(compute_delay_ms);
    connect(&_computeTimer, &QTimer::timeout, this, [this]() {
        if (f_enabled->value().toBool())
            compute();
    });

    _refreshTimer.setInterval(forecast_period_ms);
    connect(&_refreshTimer, &QTimer::timeout, this, &Weather::refresh);

    connect(f_enabled, &Fact::valueChanged, this, &Weather::onEnabledChanged);
    connect(f_layer, &Fact::valueChanged, this, [this]() {
        setSelected(-1);
        setCursor({});
        emit layerChanged();
        updateRain();
        updateRainPicture();
    });
    connect(f_departure, &Fact::valueChanged, this, [this]() {
        emit departureChanged();
        _computeTimer.start();
    });
    connect(f_airspeed, &Fact::valueChanged, this, [this]() { _computeTimer.start(); });

    connect(Fleet::instance(), &Fleet::currentChanged, this, &Weather::bindUnit);
    connect(App::instance(), &App::loadingFinished, this, [this]() {
        bindUnit();
        onEnabledChanged();
    });

    loadQml("qrc:/" PLUGIN_NAME "/WeatherMapLayer.qml"); // the wind and the precipitation on the map
    loadQml("qrc:/" PLUGIN_NAME "/WeatherMapPanel.qml"); // the panel of the layer over the map
}

int Weather::departureMax() const
{
    return departure_max_h;
}

void Weather::setStatus(const QString &status)
{
    if (_status == status)
        return;
    _status = status;
    setDescr(_status.isEmpty() ? tr("Weather along the route") : _status);
    emit statusChanged();
}
void Weather::setSelected(int row)
{
    if (_selected == row)
        return;
    _selected = row;
    emit selectedChanged();
}
void Weather::setCursor(const QGeoCoordinate &c)
{
    if (_cursor == c || (!_cursor.isValid() && !c.isValid()))
        return;
    _cursor = c;
    emit cursorChanged();
}
void Weather::setAirSection(const QVariantMap &section)
{
    if (_section.isEmpty() && section.isEmpty())
        return;
    _section = section;
    emit airSectionChanged();
}

int Weather::stride() const
{
    return _points->stride();
}

void Weather::setStride(int v)
{
    if (_points->stride() == qMax(1, v))
        return;
    setSelected(-1);
    _points->setStride(v);
    emit strideChanged();
}

void Weather::onEnabledChanged()
{
    bool v = f_enabled->value().toBool();
    setActive(v);
    if (v) {
        _refreshTimer.start();
        scheduleRebuild();
        return;
    }
    _refreshTimer.stop();
    _rebuildTimer.stop();
    _computeTimer.stop();
    if (_reply)
        _reply->abort();
    if (_rainReply)
        _rainReply->abort();
    clear();
    setStatus({});
}

void Weather::clear()
{
    _legs.clear();
    clearNavTimes(_wps);
    _wps.clear();
    _points->reset({});
    setSelected(-1);
    setCursor({});
    setAirSection({});
    updateRainPicture();
    if (!_summary.isEmpty()) {
        _summary.clear();
        emit summaryChanged();
    }
}

// The times of the waypoints with the forecast wind, for the mission planner: it shows
// the options "navTime" (the leg) and "navTotalTime" (from the route start), s
void Weather::setNavTimes(const QList<RoutePoint> &points)
{
    for (const auto &rp : points) {
        if (!rp.waypoint || rp.leg < 0 || rp.leg >= _wps.size())
            continue;
        auto wp = _wps.at(rp.leg);
        if (!wp)
            continue;
        // both at once: one change of the options
        auto opts = wp->opts();
        opts["navTime"] = qRound(rp.legTime);
        opts["navTotalTime"] = qRound(rp.eta);
        wp->setOpts(opts);
    }
}
void Weather::clearNavTimes(const QList<QPointer<Waypoint>> &wps)
{
    for (const auto &wp : wps) {
        if (!wp)
            continue;
        auto opts = wp->opts();
        opts.remove("navTime");
        opts.remove("navTotalTime");
        wp->setOpts(opts);
    }
}

// mission reference altitude (home) of the current unit
Fact *Weather::refFact() const
{
    if (!_unit || !_unit->f_mandala)
        return nullptr;
    return _unit->f_mandala->fact(mandala::est::nav::ref::hmsl::uid);
}

// the mission of the current unit: rebuild on edits
void Weather::bindUnit()
{
    if (_watcher) {
        delete _watcher;
        _watcher = nullptr;
    }
    _unit = Fleet::instance()->current();
    if (!_unit || !_unit->f_mission) {
        scheduleRebuild();
        return;
    }
    _watcher = new QObject(this);
    auto wps = _unit->f_mission->f_wp;
    connect(wps, &MissionGroup::distanceChanged, _watcher, [this]() { scheduleRebuild(); });
    // waypoints added or removed: connect to the new ones
    // (queued: bindUnit deletes the watcher, not from its own slot)
    connect(wps, &Fact::sizeChanged, _watcher, [this]() {
        QMetaObject::invokeMethod(this, &Weather::bindUnit, Qt::QueuedConnection);
    });
    for (int i = 0; i < wps->size(); ++i) {
        auto wp = qobject_cast<Waypoint *>(wps->child(i));
        if (!wp)
            continue;
        for (auto f : {wp->f_altitude, wp->f_amsl})
            connect(f, &Fact::valueChanged, _watcher, [this]() { scheduleRebuild(); });
        // moved: the length of the route may stay the same (a single waypoint has none)
        connect(wp, &MissionItem::geoPathChanged, _watcher, [this]() { scheduleRebuild(); });
    }
    if (auto ref = refFact())
        connect(ref, &Fact::valueChanged, _watcher, [this]() { scheduleRebuild(); });
    bindTerrain();
    scheduleRebuild();
}

// The elevation map keeps the height the altitudes of the mission are counted from (the
// start: the runway, the home), for its chart and its checks of the route against the
// terrain. While that plugin works it is taken from there, so both plugins put the route at
// the same altitudes
void Weather::bindTerrain()
{
    if (_missionTerrain) {
        disconnect(_missionTerrain, nullptr, this, nullptr);
        _missionTerrain = nullptr;
    }
    if (!_elevation) {
        auto tools = AppRoot::instance() ? AppRoot::instance()->f_tools : nullptr;
        _elevation = tools ? tools->child("elevationmap") : nullptr;
        if (_elevation)
            connect(_elevation, SIGNAL(activeChanged()), this, SLOT(onElevationChanged()));
    }
    if (!_elevation || !_elevation->property("active").toBool() || !_unit || !_unit->f_mission)
        return;
    QObject *mission = _unit->f_mission;
    QObject *terrain = nullptr;
    QMetaObject::invokeMethod(_elevation,
                              "missionTerrain",
                              Q_RETURN_ARG(QObject *, terrain),
                              Q_ARG(QObject *, mission));
    _missionTerrain = terrain;
    if (_missionTerrain)
        connect(_missionTerrain, SIGNAL(startElevationChanged()), this, SLOT(onTerrainChanged()));
}

void Weather::onElevationChanged()
{
    bindTerrain();
    scheduleRebuild();
}

void Weather::onTerrainChanged()
{
    scheduleRebuild();
}

void Weather::setTerrainMin(double v)
{
    if (!std::isfinite(v))
        v = qQNaN();
    if ((qIsNaN(v) && qIsNaN(_terrainMin)) || std::abs(v - _terrainMin) < 1)
        return;
    _terrainMin = v;
    emit terrainMinChanged();
    _computeTimer.start();
}

void Weather::scheduleRebuild()
{
    if (!f_enabled->value().toBool())
        return;
    _rebuildTimer.start();
}

// legs from the mission waypoints: path and altitude
bool Weather::buildRoute()
{
    _legs.clear();
    const auto old = _wps;
    _wps.clear();
    _refValid = false;
    _refHmsl = 0;
    if (!_unit || !_unit->f_mission) {
        clearNavTimes(old);
        return false;
    }
    if (auto ref = refFact()) {
        _refHmsl = ref->value().toDouble();
        _refValid = std::isfinite(_refHmsl) && _refHmsl != 0;
    }
    // the start height of the elevation map goes before it, see bindTerrain()
    if (_missionTerrain) {
        const double start = _missionTerrain->property("startElevation").toDouble();
        if (std::isfinite(start)) {
            _refHmsl = start;
            _refValid = true;
        }
    }
    auto wps = _unit->f_mission->f_wp;
    for (int i = 0; i < wps->size(); ++i) {
        auto wp = qobject_cast<Waypoint *>(wps->child(i));
        if (!wp)
            continue;
        RouteLeg leg;
        leg.path = wp->geoPath(); // from the previous waypoint (or the start point) to this one
        leg.alt = wp->f_altitude->value().toDouble();
        leg.amsl = wp->f_amsl->value().toBool();
        _legs.append(leg);
        _wps.append(wp);
    }
    // the waypoints of the mission shown before
    for (const auto &wp : old) {
        if (wp && !_wps.contains(wp))
            clearNavTimes({wp});
    }
    return !_legs.isEmpty();
}

// forecast points every grid along the route and the route end
QList<QGeoCoordinate> Weather::forecastNodes() const
{
    QList<QGeoCoordinate> nodes;
    double total = 0;
    for (const auto &leg : _legs) {
        const auto &p = leg.path.path();
        for (int i = 1; i < p.size(); ++i)
            total += p.at(i - 1).distanceTo(p.at(i));
    }
    double grid = forecast_grid_m;
    if (total / grid > nodes_max - 1)
        grid = total / (nodes_max - 1);

    double dist = 0;
    double next = 0;
    QGeoCoordinate last;
    for (const auto &leg : _legs) {
        const auto &p = leg.path.path();
        for (int i = 1; i < p.size(); ++i) {
            const auto &a = p.at(i - 1);
            const auto &b = p.at(i);
            double len = a.distanceTo(b);
            double az = a.azimuthTo(b);
            while (next <= dist + len) {
                nodes.append(a.atDistanceAndAzimuth(next - dist, az));
                next += grid;
            }
            dist += len;
            last = b;
        }
    }
    if (last.isValid() && (nodes.isEmpty() || nodes.last().distanceTo(last) > grid / 4))
        nodes.append(last);
    if (nodes.isEmpty()) {
        // no path (a single waypoint without the start point): the waypoints themselves
        for (const auto &leg : _legs) {
            if (!leg.path.path().isEmpty())
                nodes.append(leg.path.path().last());
        }
    }
    return nodes;
}

// the loaded forecast still covers the route: every node is close (within the limit) to a
// loaded one
bool Weather::nodesCover(const QList<QGeoCoordinate> &nodes, double limit) const
{
    if (_nodes.isEmpty())
        return false;
    for (const auto &n : nodes) {
        double best = 1e12;
        for (const auto &f : _nodes)
            best = qMin(best, f.coordinate.distanceTo(n));
        if (best > limit)
            return false;
    }
    return true;
}

void Weather::rebuild()
{
    if (!f_enabled->value().toBool())
        return;
    if (!buildRoute()) {
        clear();
        setStatus(_unit ? tr("No mission") : tr("No unit"));
        return;
    }
    auto nodes = forecastNodes();
    auto now = QDateTime::currentMSecsSinceEpoch();
    bool expired = _forecastStale || now - _forecastTimeMs > forecast_period_ms;
    if (!_reply && (expired || !nodesCover(nodes, forecast_grid_m * 0.75)) && now >= _retryMs)
        requestForecast(nodes);
    updateRain();
    compute();
}

void Weather::refresh()
{
    if (!f_enabled->value().toBool())
        return;
    // the time of the loaded forecast is kept: it stays in use (and shown) if the request fails
    _forecastStale = true;
    _retryMs = 0;
    _rainStale = true;
    _rainRetryMs = 0;
    rebuild();
}

// hourly forecast of the variables for the places
QNetworkReply *Weather::request(const QList<QGeoCoordinate> &places, const QStringList &variables)
{
    QStringList lat, lon;
    for (const auto &c : places) {
        lat.append(QString::number(c.latitude(), 'f', 4));
        lon.append(QString::number(c.longitude(), 'f', 4));
    }
    QUrlQuery q;
    q.addQueryItem("latitude", lat.join(','));
    q.addQueryItem("longitude", lon.join(','));
    q.addQueryItem("hourly", variables.join(','));
    q.addQueryItem("wind_speed_unit", "ms");
    q.addQueryItem("forecast_days", QString::number(forecast_days));
    q.addQueryItem("timezone", "UTC");
    QUrl url(api_url);
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, "apx-gcs");
    req.setTransferTimeout(30000);
    setProgress(0);
    return _net.get(req);
}

void Weather::requestForecast(const QList<QGeoCoordinate> &nodes)
{
    if (nodes.isEmpty())
        return;
    _requested = nodes;
    _reply = request(nodes, forecastVariables());
    connect(_reply, &QNetworkReply::finished, this, &Weather::onReply);
}

// the area of the route with the margins around it (1 is the whole margin)
bool Weather::routeArea(double margin, double *west, double *east, double *south, double *north) const
{
    // The longitudes go on over 180 as the route does: a route across the antimeridian is
    // an area around it (170...190), not the world between -180 and 180. The grid of the
    // precipitation knows such longitudes, see RainGrid
    double w = 1e9, e = -1e9, s = 1e9, n = -1e9;
    double lon = qQNaN();
    for (const auto &leg : _legs) {
        for (const auto &c : leg.path.path()) {
            lon = qIsNaN(lon) ? c.longitude() : lon + RainGrid::wrap(c.longitude() - lon);
            w = qMin(w, lon);
            e = qMax(e, lon);
            s = qMin(s, c.latitude());
            n = qMax(n, c.latitude());
        }
    }
    if (w > e || s > n)
        return false;
    const double deg_m = 111320;
    const double mlat = qMax((n - s) * rain_margin, rain_margin_min_m / deg_m) * margin;
    const double mlon = qMax((e - w) * rain_margin,
                             rain_margin_min_m / (deg_m * qMax(0.1, std::cos(qDegreesToRadians((s + n) / 2)))))
                        * margin;
    *west = w - mlon;
    *east = e + mlon;
    // not more than once around the world
    if (*east - *west > 360) {
        const double mid = (w + e) / 2;
        *west = mid - 180;
        *east = mid + 180;
    }
    *south = qMax(-85.0, s - mlat);
    *north = qMin(85.0, n + mlat);
    return true;
}

// the precipitation around the route is requested while its layer is shown
void Weather::updateRain()
{
    if (!f_enabled->value().toBool() || layer() != Precipitation || _rainReply)
        return;
    double w, e, s, n;
    if (!routeArea(rain_keep, &w, &e, &s, &n))
        return;
    const auto now = QDateTime::currentMSecsSinceEpoch();
    const bool expired = _rainStale || now - _rainTimeMs > forecast_period_ms;
    if ((!expired && _rain.covers(w, e, s, n)) || now < _rainRetryMs)
        return;
    routeArea(1, &w, &e, &s, &n);
    _rainRequested = RainGrid::area(w, e, s, n, rain_grid, rain_grid);
    _rainReply = request(_rainRequested.places(), rainVariables());
    connect(_rainReply, &QNetworkReply::finished, this, &Weather::onRainReply);
}

void Weather::onRainReply()
{
    auto reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();
    // the reply lives until the event loop: the next request must not wait for that
    if (reply == _rainReply)
        _rainReply = nullptr;
    if (!_reply || _reply->isFinished())
        setProgress(-1);

    QString error;
    if (reply->error() != QNetworkReply::NoError) {
        if (reply->error() == QNetworkReply::OperationCanceledError && !f_enabled->value().toBool())
            return;
        int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        error = code ? tr("Forecast: HTTP %1").arg(code)
                     : tr("Forecast: %1").arg(reply->errorString().section(" - ", -1));
    } else {
        auto grid = _rainRequested;
        if (parseRain(reply->readAll(), &grid, &error)) {
            _rain = grid;
            _rainTimeMs = QDateTime::currentMSecsSinceEpoch();
            _rainStale = false;
        } else {
            error = tr("Forecast: %1").arg(error);
        }
    }
    _rainError = error;
    if (!error.isEmpty()) {
        _rainRetryMs = QDateTime::currentMSecsSinceEpoch() + forecast_retry_ms;
        QTimer::singleShot(forecast_retry_ms, this, [this]() {
            if (QDateTime::currentMSecsSinceEpoch() >= _rainRetryMs - forecast_retry_slack_ms)
                _rainRetryMs = 0;
            updateRain();
        });
    }
    updateRainPicture();
    // the route moved out of the area while the request was in progress
    if (error.isEmpty())
        updateRain();
}

void Weather::updateRainPicture()
{
    QVariantMap m;
    if (f_enabled->value().toBool() && layer() == Precipitation && !_legs.isEmpty()) {
        // The picture loaded is of its area. For a route out of it (another unit or
        // mission, while the request for this one is in progress or has failed) it is
        // not the weather around: nothing is shown but the request, see WeatherPanel.qml
        double w, e, s, n;
        if (routeArea(0, &w, &e, &s, &n) && _rain.covers(w, e, s, n))
            m = _rain.picture(departEpoch(), rain_picture);
        if (!_rainError.isEmpty())
            m["error"] = _rainError;
        m["loading"] = !_rainReply.isNull() && !_rainReply->isFinished();
    }
    if (m.isEmpty() && _rainPicture.isEmpty())
        return;
    _rainPicture = m;
    emit rainChanged();
}

qint64 Weather::departEpoch() const
{
    return QDateTime::currentSecsSinceEpoch() + qint64(departure()) * 3600;
}

void Weather::onReply()
{
    auto reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();
    if (reply == _reply)
        _reply = nullptr;
    if (!_rainReply || _rainReply->isFinished())
        setProgress(-1);

    auto fail = [this](const QString &error) {
        _error = error;
        _retryMs = QDateTime::currentMSecsSinceEpoch() + forecast_retry_ms;
        compute(); // the route without the forecast (or with the previous one)
        QTimer::singleShot(forecast_retry_ms, this, [this]() {
            if (QDateTime::currentMSecsSinceEpoch() >= _retryMs - forecast_retry_slack_ms)
                _retryMs = 0;
            scheduleRebuild();
        });
    };

    if (reply->error() != QNetworkReply::NoError) {
        if (reply->error() == QNetworkReply::OperationCanceledError && !f_enabled->value().toBool())
            return;
        int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        fail(code ? tr("Forecast: HTTP %1").arg(code)
                  : tr("Forecast: %1").arg(reply->errorString().section(" - ", -1)));
        return;
    }

    QList<ForecastNode> nodes;
    QString error;
    if (!parseForecast(reply->readAll(), _requested, &nodes, &error)) {
        fail(tr("Forecast: %1").arg(error));
        return;
    }
    _nodes = nodes;
    _forecastTimeMs = QDateTime::currentMSecsSinceEpoch();
    _forecastStale = false;
    _error.clear();
    compute();
    // the route moved while the request was in progress
    if (!nodesCover(forecastNodes(), forecast_grid_m * 0.75))
        scheduleRebuild();
}

// the route with the forecast and the navigation computation
void Weather::compute()
{
    if (_legs.isEmpty()) {
        clear();
        return;
    }
    // altitude reference for AGL waypoints: the start height of the elevation map, home,
    // or the model terrain at the start
    // A forecast loaded for another place (another unit or mission, while the request for
    // this one is in progress or has failed) is not the weather of this route
    static const QList<ForecastNode> none;
    const auto &nodes = nodesCover(forecastNodes(), forecast_far_m) ? _nodes : none;
    const qint64 depart = departEpoch();
    double ref = _refValid ? _refHmsl : 0;
    if (!_refValid && !nodes.isEmpty()) {
        // The places of the forecast keep the order they were asked in, which is not
        // the order of this route when it was turned around: the place is looked for
        QGeoCoordinate start;
        for (const auto &leg : _legs) {
            if (!leg.path.path().isEmpty()) {
                start = leg.path.path().first();
                break;
            }
        }
        const double h = start.isValid() ? sampleNodes(nodes, start, 0, depart).elevation : qQNaN();
        ref = qIsNaN(h) ? nodes.first().elevation : h;
    }
    double ias = f_airspeed->value().toDouble();
    if (!(ias > 0))
        ias = airspeed_default;

    auto route = computeRoute(_legs, nodes, ref, depart, ias, _terrainMin);
    setSelected(-1);
    setCursor({});
    _points->reset(route.points);
    setNavTimes(route.points);
    setAirSection(route.section);
    updateRainPicture();

    QVariantMap m = route.summary;
    m["error"] = _error;
    m["forecastMs"] = _forecastTimeMs;
    const bool forecast = !nodes.isEmpty();
    const double dist = m.value("distance").toDouble();
    const int unflyableLeg = m.value("unflyableLeg").toInt();
    const double iceDist = m.value("icingDist").toDouble();
    const double cloudDist = m.value("cloudDist").toDouble();
    const double aboveDist = m.value("aboveBaseDist").toDouble();
    const double precipMax = m.value("precipMax").toDouble();

    // what to mind, by the layers (the Layer enum)
    QStringList wind, clouds, temperature, precipitation;
    if (unflyableLeg >= 0)
        wind << tr("Wind is stronger than the airspeed on the leg to WP%1").arg(unflyableLeg + 1);
    if (iceDist > 0) {
        const auto icing = tr("Icing: %1 km in cloud below zero").arg(iceDist / 1000, 0, 'f', 1);
        clouds << icing;
        temperature << icing;
    }
    if (cloudDist > 0)
        clouds << tr("In cloud: %1 km of the route").arg(cloudDist / 1000, 0, 'f', 1);
    if (aboveDist > 0)
        clouds << tr("Above the cloud base: %1 km of the route").arg(aboveDist / 1000, 0, 'f', 1);
    if (precipMax >= precip_warn_mmh)
        precipitation << tr("Precipitation on the route up to %1 mm/h").arg(precipMax, 0, 'f', 1);
    m["warnings"] = QVariantList{wind, clouds, temperature, precipitation};

    _summary = m;
    emit summaryChanged();

    QString status = _error;
    if (status.isEmpty()) {
        if (!forecast)
            status = tr("Route %1 km, no forecast").arg(dist / 1000, 0, 'f', 1);
        else
            status = tr("Route %1 km, wind %2-%3 m/s, forecast %4 UTC")
                         .arg(dist / 1000, 0, 'f', 1)
                         .arg(m.value("windMin").toDouble(), 0, 'f', 0)
                         .arg(m.value("windMax").toDouble(), 0, 'f', 0)
                         .arg(QDateTime::fromMSecsSinceEpoch(_forecastTimeMs, QTimeZone::utc()).toString("HH:mm"));
    }
    setStatus(status);
}
