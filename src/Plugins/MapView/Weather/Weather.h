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

#include "WeatherForecast.h"
#include "WeatherModel.h"
#include "WeatherRoute.h"

#include <Fact/Fact.h>
#include <QtCore>
#include <QtNetwork>
#include <QtPositioning>

class Unit;
class Waypoint;

// Weather along the mission route, one layer at a time: the wind at the planned altitude on
// the map, the cloud and the temperature by the altitudes along the route, the precipitation
// over the map. The times of the mission waypoints are computed with the forecast wind
class Weather : public Fact
{
    Q_OBJECT

    Q_PROPERTY(QAbstractListModel *points READ points CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    // row of the route point with the info panel pinned on the map (click), -1 is none
    Q_PROPERTY(int selected READ selected WRITE setSelected NOTIFY selectedChanged)
    // the map shows every stride-th point (set from the map zoom), the waypoints always
    Q_PROPERTY(int stride READ stride WRITE setStride NOTIFY strideChanged)

    // The settings for the map items. The names differ from the names of the setting facts:
    // a child fact is reached from QML by its name
    // what is shown, the Layer enum
    Q_PROPERTY(int shownLayer READ layer WRITE setLayer NOTIFY layerChanged)
    // departure, hours from now
    Q_PROPERTY(int departureHours READ departure WRITE setDeparture NOTIFY departureChanged)
    Q_PROPERTY(int departureMax READ departureMax CONSTANT)
    // the route as a whole: totals, extremes, the weather at the start and the warnings
    Q_PROPERTY(QVariantMap summary READ summary NOTIFY summaryChanged)
    // The air along the route by the altitudes (RouteResult::section), for the charts.
    // Not "section": that is the section of the fact in the menu it is listed in
    Q_PROPERTY(QVariantMap airSection READ airSection NOTIFY airSectionChanged)
    // precipitation around the route at the departure time (RainGrid::picture), with the
    // "error" of the request; empty when the layer is not shown
    Q_PROPERTY(QVariantMap rain READ rain NOTIFY rainChanged)
    // The lowest terrain under the route [m MSL], NaN when not known. Told by the charts
    // while they draw the terrain of the elevation map: they go down to it
    Q_PROPERTY(double terrainMin READ terrainMin WRITE setTerrainMin NOTIFY terrainMinChanged)
    // the place of the route pointed on a chart, marked on the map; invalid is none
    Q_PROPERTY(QGeoCoordinate cursor READ cursor WRITE setCursor NOTIFY cursorChanged)

public:
    explicit Weather(Fact *parent = nullptr);

    enum Layer { Wind, Clouds, Temperature, Precipitation };
    Q_ENUM(Layer)

    Fact *f_enabled;
    Fact *f_layer;
    Fact *f_airspeed;
    Fact *f_departure;

    QAbstractListModel *points() const { return _points; }
    QString status() const { return _status; }
    int selected() const { return _selected; }
    void setSelected(int row);
    int stride() const;
    void setStride(int v);

    int layer() const { return f_layer->value().toInt(); }
    void setLayer(int v) { f_layer->setValue(v); }
    int departure() const { return f_departure->value().toInt(); }
    void setDeparture(int v) { f_departure->setValue(v); }
    int departureMax() const;
    QVariantMap summary() const { return _summary; }
    QVariantMap airSection() const { return _section; }
    QVariantMap rain() const { return _rainPicture; }
    QGeoCoordinate cursor() const { return _cursor; }
    double terrainMin() const { return _terrainMin; }
    void setTerrainMin(double v);
    void setCursor(const QGeoCoordinate &c);

private:
    WeatherModel *_points;

    QNetworkAccessManager _net;
    QPointer<QNetworkReply> _reply;
    QTimer _rebuildTimer; // debounce of the mission edits
    QTimer _refreshTimer; // forecast period
    QTimer _computeTimer; // debounce of the settings

    QPointer<Unit> _unit;
    QObject *_watcher{nullptr}; // context of the mission connections, deleted on rebind

    QList<RouteLeg> _legs;
    QList<QPointer<Waypoint>> _wps; // the waypoints of the legs
    double _refHmsl{0}; // mission reference altitude (home), m MSL
    bool _refValid{false};

    // The elevation map plugin and what it keeps of the mission, when it is there and
    // works. Asked by names: the plugins are not linked together
    QPointer<QObject> _elevation;
    QPointer<QObject> _missionTerrain;
    void bindTerrain();
    double _terrainMin{qQNaN()};

    QList<ForecastNode> _nodes;
    QList<QGeoCoordinate> _requested; // nodes of the request in progress
    qint64 _forecastTimeMs{0};
    qint64 _retryMs{0};
    bool _forecastStale{false}; // to be requested again (the hourly refresh)

    // precipitation around the route, loaded while its layer is shown
    QPointer<QNetworkReply> _rainReply;
    RainGrid _rain;
    RainGrid _rainRequested;
    qint64 _rainTimeMs{0};
    qint64 _rainRetryMs{0};
    bool _rainStale{false};
    QString _rainError;
    QVariantMap _rainPicture;
    QVariantMap _section;
    QGeoCoordinate _cursor;

    int _selected{-1};
    QString _status;
    QString _error;
    QVariantMap _summary;
    void setStatus(const QString &status);

    Fact *refFact() const;
    void bindUnit();
    void scheduleRebuild();
    bool buildRoute();
    QList<QGeoCoordinate> forecastNodes() const;
    bool nodesCover(const QList<QGeoCoordinate> &nodes, double limit) const;
    void requestForecast(const QList<QGeoCoordinate> &nodes);
    QNetworkReply *request(const QList<QGeoCoordinate> &places, const QStringList &variables);
    qint64 departEpoch() const;
    void compute();
    void clear();
    void setAirSection(const QVariantMap &section);

    bool routeArea(double margin, double *west, double *east, double *south, double *north) const;
    void updateRain();
    void updateRainPicture();

    void setNavTimes(const QList<RoutePoint> &points);
    void clearNavTimes(const QList<QPointer<Waypoint>> &wps);

private slots:
    void onEnabledChanged();
    void onElevationChanged();
    void onTerrainChanged();
    void rebuild();
    void onReply();
    void onRainReply();
    void refresh();

signals:
    void statusChanged();
    void selectedChanged();
    void strideChanged();
    void layerChanged();
    void departureChanged();
    void summaryChanged();
    void airSectionChanged();
    void rainChanged();
    void cursorChanged();
    void terrainMinChanged();
};
