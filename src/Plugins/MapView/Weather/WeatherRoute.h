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

#include <QtCore>
#include <QtPositioning>

// one mission leg: the path to the waypoint and its altitude
struct RouteLeg
{
    QGeoPath path;
    double alt{0}; // waypoint altitude
    bool amsl{false};
    bool atrack{false}; // linear altitude control along the leg
};

struct RouteResult
{
    QList<RoutePoint> points;
    // totals, extremes and the weather at the start; values with no forecast are NaN
    QVariantMap summary;
    // The air along the route by the altitudes, for the charts; empty with no forecast.
    // Every column is taken at the time the route gets to it:
    //   cols, rows      size of the grid
    //   distance        of the route, m: the columns are even from 0 to it
    //   altMin, altMax  m MSL: the rows are even from the lower to the upper
    //   temp, cloud     [row * cols + col] deg C and cover %, NaN when not known
    //   alt, ground, base, freezing   [col] m MSL: the planned altitude, the model terrain,
    //                   the base of the lowest cloud layer (NaN: none) and the 0 deg C level
    //   latitude, longitude   [col] place of the column on the map
    //   waypoints       distances of the waypoints, m
    QVariantMap section;
};

// route points every 100 m and on the waypoints: planned altitude, the forecast on it at the
// time of arrival and the flight with this wind.
//   ref     altitude of the AGL waypoints reference (home), m MSL
//   depart  start of the flight, epoch seconds
//   ias     cruise indicated airspeed, m/s
//   floor   the lowest terrain known under the route, m MSL: the charts go down to it;
//           NaN when only the terrain of the forecast model is known
RouteResult computeRoute(const QList<RouteLeg> &legs,
                         const QList<ForecastNode> &nodes,
                         double ref,
                         qint64 depart,
                         double ias,
                         double floor);
