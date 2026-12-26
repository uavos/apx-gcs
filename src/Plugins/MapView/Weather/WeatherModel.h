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

#include <QtCore>
#include <QtPositioning>

// one point of the mission route: the forecast at its planned altitude and time of arrival,
// and the navigation computation with this wind
struct RoutePoint
{
    QGeoCoordinate coordinate;
    int leg{0};           // destination waypoint index (0 based)
    bool waypoint{false}; // the point is the waypoint itself
    double dist{0};       // from the route start, m
    double track{0};      // course of the route on the point, deg
    double altMsl{0};     // planned altitude, m MSL
    double altAgl{0};     // planned altitude above the mission reference (home), m

    // forecast, NaN when there is none
    double windSpeed{qQNaN()};  // at the planned altitude, m/s
    double windDir{qQNaN()};    // wind from, deg
    double temp{qQNaN()};       // at the planned altitude, deg C
    double cloud{qQNaN()};      // cloud cover at the planned altitude, %
    double cloudTotal{qQNaN()}; // total cloud cover of the sky, %
    double cloudBase{qQNaN()};  // estimated base of the lowest cloud layer, m MSL (NaN: none below 5 km)
    double precip{qQNaN()};     // precipitation at the surface, mm/h
    double precipProb{qQNaN()}; // precipitation probability, %
    double gusts{qQNaN()};      // wind gusts at the surface, m/s
    double freezing{qQNaN()};   // height of the 0 deg C level, m MSL
    int code{-1};               // WMO weather code
    bool icing{false};          // in cloud at 0...-20 deg C
    bool aboveBase{false};      // at or above the base of the lowest cloud layer

    // navigation
    double tas{0};                // true airspeed, m/s
    double gs{0};                 // ground speed, m/s
    double heading{0};            // heading to keep the course, deg
    double wca{0};                // wind correction angle (heading - course), deg
    double headwind{qQNaN()};     // along the course, m/s, negative is the tailwind
    double crosswind{qQNaN()};    // across the course, m/s, positive blows from the left
    double eta{0};                // time of flight from the route start, s
    qint64 etaMs{0};              // time of arrival, ms since epoch
    bool unflyable{false};        // the wind is stronger than the airspeed can hold

    // the leg to the waypoint (waypoint points only)
    double legDist{0};            // m
    double legTime{0};            // s
    double legStill{0};           // time of the leg in still air, s
    double legHeadwind{qQNaN()};  // mean headwind along the leg, m/s
    double legCrosswind{qQNaN()}; // strongest crosswind on the leg, m/s (unsigned)
};

class WeatherModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles {
        CoordinateRole = Qt::UserRole + 1,
        LegRole,
        WaypointRole,
        DistRole,
        TrackRole,
        AltMslRole,
        AltAglRole,
        WindSpeedRole,
        WindDirRole,
        TempRole,
        CloudRole,
        CloudTotalRole,
        CloudBaseRole,
        PrecipRole,
        PrecipProbRole,
        GustsRole,
        FreezingRole,
        CodeRole,
        IcingRole,
        AboveBaseRole,
        TasRole,
        GsRole,
        HeadingRole,
        WcaRole,
        HeadwindRole,
        CrosswindRole,
        EtaRole,
        EtaMsRole,
        UnflyableRole,
        LegDistRole,
        LegTimeRole,
        LegStillRole,
        LegHeadwindRole,
        LegCrosswindRole,
    };

    explicit WeatherModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // all route points; the model shows every stride-th point and the waypoints,
    // at most shown_max rows (the stride is raised when the route is long)
    void reset(const QList<RoutePoint> &list);
    void setStride(int stride);
    int stride() const { return _stride; }
    int allCount() const { return _all.size(); }

private:
    static constexpr int shown_max = 800;
    QList<RoutePoint> _all;
    QList<RoutePoint> _items; // shown
    int _stride{1};
    void rebuild();
};
