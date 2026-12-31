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

// forecast at one place, altitude and time
struct WeatherSample
{
    bool valid{false};

    // at the altitude
    double u{qQNaN()};     // wind east component, m/s (blowing to)
    double v{qQNaN()};     // wind north component, m/s
    double t{qQNaN()};     // temperature, deg C
    double p{qQNaN()};     // pressure, hPa
    double cloud{qQNaN()}; // cloud cover of the layer, %

    // of the whole column
    double cloudBase{qQNaN()}; // estimated base of the lowest cloud layer, m MSL
    double cloudTotal{qQNaN()};
    double cloudLow{qQNaN()};
    double cloudMid{qQNaN()};
    double cloudHigh{qQNaN()};
    double freezing{qQNaN()}; // 0 deg C level, m MSL

    // at the surface
    double elevation{qQNaN()}; // model terrain, m MSL
    double t2m{qQNaN()};
    double dew{qQNaN()};
    double qnh{qQNaN()}; // hPa
    double precip{qQNaN()};
    double precipProb{qQNaN()};
    double gusts{qQNaN()};
    int code{-1}; // WMO weather code

    // a + (b - a) * k, a value missing in one of them is taken from the other
    static WeatherSample mix(const WeatherSample &a, const WeatherSample &b, double k);
};

// Open-Meteo hourly forecast at one point of the route
struct ForecastNode
{
    struct Level
    {
        double h; // height, m MSL
        double u; // wind east component, m/s (blowing to)
        double v; // wind north component, m/s
        double t; // temperature, deg C
        double cloud; // cloud cover, %
        double p; // pressure, hPa
    };
    // values with no height
    struct Surface
    {
        double t2m, dew, qnh;
        double cloudTotal, cloudLow, cloudMid, cloudHigh, cloudBase;
        double precip, precipProb, gusts, freezing;
        int code;
    };
    QGeoCoordinate coordinate;
    double elevation{0};         // model terrain, m MSL
    QList<qint64> hours;         // epoch seconds (UTC) of the hourly values
    QList<QList<Level>> profile; // [hour] levels sorted by height, a value may be NaN
    QList<Surface> surface;      // [hour]

    WeatherSample sample(int hour, double altMsl) const;
    // interpolated between the hours, the first or the last hour out of the range
    WeatherSample sampleAt(qint64 epoch, double altMsl) const;
};

// hourly variables of the forecast request
QStringList forecastVariables();

// nodes from the reply to the request for these places; the reason on a failure
bool parseForecast(const QByteArray &json,
                   const QList<QGeoCoordinate> &requested,
                   QList<ForecastNode> *nodes,
                   QString *error);

// forecast at the point: distance weighted of the two nearest nodes
WeatherSample sampleNodes(const QList<ForecastNode> &nodes, const QGeoCoordinate &c, double altMsl, qint64 epoch);

// what falls, by the WMO weather code; rain when the code is not of a precipitation
enum PrecipKind { PrecipRain, PrecipSnow, PrecipSleet, PrecipThunderstorm };
int precipKind(int code);

// Hourly precipitation at the surface on a grid of places around the route: the map overlay
struct RainGrid
{
    int cols{0}, rows{0}; // places, the rows go from the south
    // The area. Across the antimeridian the longitudes go on over 180 (170...190), so the
    // east is always more than the west. A longitude asked about is taken into this range
    double west{0}, east{0}, south{0}, north{0};
    QList<qint64> hours;         // epoch seconds (UTC) of the hourly values
    QList<QList<double>> values; // [place][hour], mm/h; place = row * cols + col
    QList<QList<double>> codes;  // [place][hour], WMO weather code

    // the places of the area, no values yet
    static RainGrid area(double west, double east, double south, double north, int cols, int rows);

    bool valid() const { return cols > 1 && rows > 1 && !hours.isEmpty() && values.size() == cols * rows; }
    QList<QGeoCoordinate> places() const;
    bool covers(double w, double e, double s, double n) const;
    // the longitude into -180...180
    static double wrap(double lon);
    // the longitude as the area has it: the one of the same place the closest to its middle
    double near(double lon) const;
    // between the places and the hours, NaN out of the area
    double at(double lat, double lon, qint64 epoch) const;
    // PrecipKind of the wettest of the places around
    int kindAt(double lat, double lon, qint64 epoch) const;

    // The picture of the area at the time for a map item, size x size values:
    //   values         mm/h, rows from the north, even in the Mercator projection
    //   latitude, longitude   centre of the picture on the map
    //   width, height  of the picture, parts of the world map side
    //   kinds          PrecipKind of the values
    //   max, maxKind   the strongest value and what it is
    QVariantMap picture(qint64 epoch, int size) const;
};

// hourly variables of the precipitation request
QStringList rainVariables();

// values of the grid from the reply to the request for its places; the reason on a failure
bool parseRain(const QByteArray &json, RainGrid *grid, QString *error);
