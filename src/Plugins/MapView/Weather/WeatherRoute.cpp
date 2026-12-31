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
#include "WeatherRoute.h"

#include <cmath>

static constexpr double route_step_m = 100;   // route points spacing
static constexpr double cloud_layer_pct = 50; // cover that makes a layer (broken)

static constexpr int section_cols = 96;
static constexpr int section_rows = 40;
static constexpr double section_above_m = 1000;  // air shown above the highest planned altitude
static constexpr double section_height_m = 2500; // and at least this much above the ground
static constexpr double section_round_m = 500;

// the air along the route by the altitudes, see RouteResult::section
static QVariantMap routeSection(const QList<RoutePoint> &points,
                                const QList<ForecastNode> &nodes,
                                qint64 depart,
                                double dist,
                                double floor)
{
    QVariantMap m;
    if (points.size() < 2 || nodes.isEmpty() || !(dist > 0))
        return m;
    const int cols = section_cols, rows = section_rows;

    // the route point of every column, with the terrain under it
    QList<const RoutePoint *> at;
    QList<double> alt, ground, base, freezing, lat, lon;
    double groundMin = qInf(), altTop = -qInf();
    int pi = 0;
    for (int c = 0; c < cols; ++c) {
        const double d = dist * c / (cols - 1);
        while (pi + 1 < points.size() && points.at(pi + 1).dist <= d)
            ++pi;
        const auto &rp = points.at(pi);
        const auto s = sampleNodes(nodes, rp.coordinate, rp.altMsl, depart + qint64(rp.eta));
        at.append(&rp);
        alt.append(rp.altMsl);
        ground.append(s.elevation);
        base.append(s.cloudBase);
        freezing.append(s.freezing);
        lat.append(rp.coordinate.latitude());
        lon.append(rp.coordinate.longitude());
        if (!qIsNaN(s.elevation))
            groundMin = qMin(groundMin, s.elevation);
        altTop = qMax(altTop, rp.altMsl);
    }
    // the terrain of the model is a height in every forecast place: a valley between
    // them may lie lower, and is shown when its terrain is known
    if (std::isfinite(floor))
        groundMin = qMin(groundMin, floor);
    if (!std::isfinite(groundMin))
        groundMin = 0;
    const double altMin = std::floor(groundMin / 100) * 100;
    const double altMax = std::ceil(qMax(altTop + section_above_m, groundMin + section_height_m) / section_round_m)
                          * section_round_m;

    QList<double> temp(cols * rows, qQNaN()), cloud(cols * rows, qQNaN());
    for (int c = 0; c < cols; ++c) {
        const auto rp = at.at(c);
        for (int r = 0; r < rows; ++r) {
            const double h = altMin + (altMax - altMin) * r / (rows - 1);
            // Under the ground of the model too: that ground is a few heights in the whole
            // route (one in every forecast place), the charts draw the ground they have over
            // these values, see WeatherSection.qml
            const auto s = sampleNodes(nodes, rp->coordinate, h, depart + qint64(rp->eta));
            temp[r * cols + c] = s.t;
            cloud[r * cols + c] = s.cloud;
        }
    }
    QList<double> waypoints;
    for (const auto &rp : points) {
        if (rp.waypoint)
            waypoints.append(rp.dist);
    }
    m["cols"] = cols;
    m["rows"] = rows;
    m["distance"] = dist;
    m["altMin"] = altMin;
    m["altMax"] = altMax;
    m["temp"] = QVariant::fromValue(temp);
    m["cloud"] = QVariant::fromValue(cloud);
    m["alt"] = QVariant::fromValue(alt);
    m["ground"] = QVariant::fromValue(ground);
    m["base"] = QVariant::fromValue(base);
    m["freezing"] = QVariant::fromValue(freezing);
    m["latitude"] = QVariant::fromValue(lat);
    m["longitude"] = QVariant::fromValue(lon);
    m["waypoints"] = QVariant::fromValue(waypoints);
    return m;
}

// smallest and largest of the values seen, NaN when none
struct Range
{
    double min{qQNaN()}, max{qQNaN()};
    void add(double v)
    {
        if (qIsNaN(v))
            return;
        min = qIsNaN(min) ? v : qMin(min, v);
        max = qIsNaN(max) ? v : qMax(max, v);
    }
};

RouteResult computeRoute(const QList<RouteLeg> &legs,
                         const QList<ForecastNode> &nodes,
                         double ref,
                         qint64 depart,
                         double ias,
                         double floor)
{
    QList<RoutePoint> out;
    Range wind, head, cross, temp, base, precip, precipProb, gusts, freezing, tas;
    double time = 0, still = 0;         // of the route, s
    double cloudDist = 0, iceDist = 0; // flown in cloud and in icing, m
    double aboveDist = 0;              // flown above the cloud base and not in a cloud of the levels, m
    int unflyableLeg = -1;
    int precipCode = -1;
    // of the leg in progress
    double legDist = 0, legTime = 0, legStill = 0, legHead = 0, legCross = 0;
    bool legWind = false;
    double distPrev = 0;

    auto addPoint = [&](const QGeoCoordinate &c, int leg, bool waypoint, double dist, double track, double altMsl) {
        RoutePoint rp;
        rp.coordinate = c;
        rp.leg = leg;
        rp.waypoint = waypoint;
        rp.dist = dist;
        // no course: a waypoint nothing leads to and nothing goes from. The wind there is
        // told, but not against a course made up: no head and cross wind, no wind triangle
        const bool course = !qIsNaN(track);
        if (!course)
            track = 0;
        rp.track = track;
        rp.altMsl = altMsl;
        rp.altAgl = altMsl - ref;
        rp.tas = ias;

        double along = 0, across = 0; // wind along the course (tail) and to the right of it
        const auto s = sampleNodes(nodes, c, altMsl, depart + qint64(time));
        if (s.valid) {
            if (!qIsNaN(s.u) && !qIsNaN(s.v)) {
                rp.windSpeed = std::hypot(s.u, s.v);
                rp.windDir = std::fmod(qRadiansToDegrees(std::atan2(-s.u, -s.v)) + 360.0, 360.0);
            }
            if (course && !qIsNaN(s.u) && !qIsNaN(s.v)) {
                const double az = qDegreesToRadians(track);
                along = s.u * std::sin(az) + s.v * std::cos(az);
                across = s.u * std::cos(az) - s.v * std::sin(az);
                rp.headwind = -along;
                rp.crosswind = across;
            }
            rp.temp = s.t;
            rp.cloud = s.cloud;
            rp.cloudTotal = s.cloudTotal;
            rp.cloudBase = s.cloudBase;
            rp.precip = s.precip;
            rp.precipProb = s.precipProb;
            rp.gusts = s.gusts;
            rp.freezing = s.freezing;
            rp.code = s.code;
            rp.icing = s.cloud >= cloud_layer_pct && s.t <= 0 && s.t >= -20;
            rp.aboveBase = !qIsNaN(s.cloudBase) && altMsl >= s.cloudBase;
            // the same indicated airspeed is faster in the thin air
            if (s.p > 0 && !qIsNaN(s.t)) {
                const double rho = s.p * 100.0 / (287.05 * (s.t + 273.15));
                rp.tas = ias * std::sqrt(1.225 / rho);
            }
        }
        // wind triangle: the heading that keeps the course and the speed over the ground
        if (std::abs(across) >= rp.tas) {
            rp.unflyable = true;
            rp.wca = across > 0 ? -90 : 90;
            rp.gs = 0;
        } else {
            const double wca = std::asin(-across / rp.tas);
            rp.wca = qRadiansToDegrees(wca);
            rp.gs = rp.tas * std::cos(wca) + along;
            rp.unflyable = rp.gs < 0.5;
        }
        rp.heading = std::fmod(track + rp.wca + 360.0, 360.0);
        if (rp.unflyable && unflyableLeg < 0)
            unflyableLeg = leg;

        // the way from the previous point is flown at the speed of this one
        const double ds = out.isEmpty() ? 0 : qMax(0.0, dist - distPrev);
        distPrev = dist;
        const double dt = ds / qMax(rp.gs, 0.5);
        time += dt;
        still += ds / rp.tas;
        legDist += ds;
        legTime += dt;
        legStill += ds / rp.tas;
        if (!qIsNaN(rp.headwind)) {
            legWind = true;
            legHead += rp.headwind * ds;
            legCross = qMax(legCross, std::abs(rp.crosswind));
        }
        if (rp.cloud >= cloud_layer_pct)
            cloudDist += ds;
        else if (rp.aboveBase)
            aboveDist += ds;
        if (rp.icing)
            iceDist += ds;
        rp.eta = time;
        rp.etaMs = (depart + qint64(time)) * 1000;

        if (waypoint) {
            rp.legDist = legDist;
            rp.legTime = legTime;
            rp.legStill = legStill;
            if (legWind) {
                rp.legHeadwind = legDist > 0 ? legHead / legDist : rp.headwind;
                rp.legCrosswind = legCross;
            }
            legDist = legTime = legStill = legHead = legCross = 0;
            legWind = false;
        }

        wind.add(rp.windSpeed);
        head.add(rp.headwind);
        cross.add(qIsNaN(rp.crosswind) ? rp.crosswind : std::abs(rp.crosswind));
        temp.add(rp.temp);
        base.add(qIsNaN(rp.cloudBase) ? rp.cloudBase : rp.cloudBase - s.elevation); // above the terrain
        if (!qIsNaN(rp.precip) && !(rp.precip <= precip.max))
            precipCode = rp.code; // of the strongest
        precip.add(rp.precip);
        precipProb.add(rp.precipProb);
        gusts.add(rp.gusts);
        freezing.add(rp.freezing);
        tas.add(rp.tas);
        out.append(rp);
    };

    double dist = 0;
    double next = 0;
    double altPrev = ref; // the start point is on the ground
    for (int li = 0; li < legs.size(); ++li) {
        const auto &leg = legs.at(li);
        const auto &p = leg.path.path();
        const double alt = leg.amsl ? leg.alt : ref + leg.alt;
        if (p.size() < 2) {
            // no path to the waypoint: the route starts here, on the course it leaves with
            if (!p.isEmpty()) {
                double course = qQNaN();
                if (li + 1 < legs.size()) {
                    const auto &q = legs.at(li + 1).path.path();
                    if (q.size() > 1)
                        course = q.at(0).azimuthTo(q.at(1));
                }
                addPoint(p.last(), li, true, dist, course, alt);
            }
            altPrev = alt;
            continue;
        }
        double legLen = 0;
        for (int i = 1; i < p.size(); ++i)
            legLen += p.at(i - 1).distanceTo(p.at(i));
        double legPos = 0;
        // A straight line from the altitude of the waypoint before to the altitude of
        // this one, as the elevation map draws the route and checks it against the terrain
        auto altAt = [&](double pos) {
            return legLen > 0 ? altPrev + (alt - altPrev) * pos / legLen : alt;
        };
        double az = 0;
        for (int i = 1; i < p.size(); ++i) {
            const auto &a = p.at(i - 1);
            const auto &b = p.at(i);
            double len = a.distanceTo(b);
            az = a.azimuthTo(b);
            while (next < dist + len) {
                double s = next - dist;
                addPoint(a.atDistanceAndAzimuth(s, az), li, false, next, az, altAt(legPos + s));
                next += route_step_m;
            }
            dist += len;
            legPos += len;
        }
        // the waypoint itself, with the course of the incoming segment
        addPoint(p.last(), li, true, dist, az, alt);
        if (next < dist + route_step_m / 2)
            next = dist + route_step_m; // no route point right next to the waypoint
        altPrev = alt;
    }
    // the route as a whole
    const bool forecast = !nodes.isEmpty();
    QVariantMap m;
    m["forecast"] = forecast;
    m["distance"] = dist;
    m["time"] = time;
    m["timeStill"] = still;
    m["airspeed"] = ias;
    m["tasMax"] = tas.max;
    m["departureMs"] = depart * 1000;
    m["arrivalMs"] = (depart + qint64(time)) * 1000;
    m["windMin"] = wind.min;
    m["windMax"] = wind.max;
    m["headwindMax"] = head.max;  // the strongest headwind, negative: the tailwind all the way
    m["headwindMin"] = head.min;  // the strongest tailwind when negative
    m["crosswindMax"] = cross.max;
    m["tempMin"] = temp.min;
    m["tempMax"] = temp.max;
    m["cloudBaseMin"] = base.min; // above the terrain
    m["cloudDist"] = cloudDist;
    m["aboveBaseDist"] = aboveDist;
    m["icingDist"] = iceDist;
    m["precipMax"] = precip.max;
    m["precipKind"] = precipKind(precipCode);
    m["precipProbMax"] = precipProb.max;
    m["gustsMax"] = gusts.max;
    m["freezingMin"] = freezing.min;
    m["unflyableLeg"] = unflyableLeg;

    // weather on the ground at the start, at the departure time
    if (forecast && !out.isEmpty()) {
        const auto &c = out.first().coordinate;
        auto s = sampleNodes(nodes, c, -1000, depart);
        s = sampleNodes(nodes, c, s.elevation + 10, depart); // the wind 10 m above the terrain
        QVariantMap st;
        if (!qIsNaN(s.u) && !qIsNaN(s.v)) {
            st["windSpeed"] = std::hypot(s.u, s.v);
            st["windDir"] = std::fmod(qRadiansToDegrees(std::atan2(-s.u, -s.v)) + 360.0, 360.0);
        }
        st["gusts"] = s.gusts;
        st["temp"] = s.t2m;
        st["dew"] = s.dew;
        st["qnh"] = s.qnh;
        st["cloudTotal"] = s.cloudTotal;
        st["cloudBase"] = qIsNaN(s.cloudBase) ? s.cloudBase : qMax(0.0, s.cloudBase - s.elevation);
        st["precip"] = s.precip;
        st["precipProb"] = s.precipProb;
        st["code"] = s.code;
        m["start"] = st;
    }

    return {out, m, routeSection(out, nodes, depart, dist, floor)};
}
