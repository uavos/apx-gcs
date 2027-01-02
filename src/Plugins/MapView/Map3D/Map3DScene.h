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

#include <QColor>
#include <QGeoCoordinate>
#include <QtCore>

// What of the mission is drawn in the 3D view. Filled by the plugin, read by the views.
struct Map3DLeg
{
    QList<QGeoCoordinate> path; // from the waypoint before (or the start) to the waypoint
    double altitude{};          // of the waypoint [m]
    bool amsl{};                // altitude is above the sea, else above the home
    QString title;
    int kind{}; // 0: as planned, 1: the first, 2: not reachable, 3: with a warning
    int index{}; // of the waypoint in the mission
    bool selected{};
    // Marks put on the waypoint by the checks of the mission (the elevation map, the zones
    // not to fly in), as the flat map shows them: the waypoint is alarmed, the path to it
    // has a colour of its own (not valid: it has none)
    bool alarm{};
    QColor pathColor;
};
struct Map3DRunway
{
    QGeoCoordinate start;
    QGeoCoordinate end;
    QGeoCoordinate app;        // where the approach starts, the start when there is none
    int approach{};            // its length [m]
    QGeoCoordinate taCenter;   // the circle flown before the approach
    double taRadius{};         // [m]
    QList<QGeoCoordinate> taPath; // the way to the circle from the last waypoint
    bool taPathShown{};
    QString title;
    int index{};
    bool selected{};
    bool active{}; // the one to land on
};
struct Map3DPoint
{
    QGeoCoordinate coordinate;
    QString title;
    int index{};
    bool selected{};
};

// a way on the ground, from the taxiway point before to this one
struct Map3DTaxiway
{
    QGeoCoordinate coordinate;
    QList<QGeoCoordinate> path; // empty of the first one
    QString title;
    int index{};
    bool selected{};
};
// a zone of the air: a body from its bottom to its top
struct Map3DZone
{
    enum Shape { Circle, Polygon, Line };
    int shape{};
    QGeoCoordinate coordinate;    // the centre of a circle, the start of a line, the mark
    double radius{};              // of a circle [m]
    QList<QGeoCoordinate> points; // of a polygon; the end of a line
    double top{};    // [m] above the sea, 0: no limit
    double bottom{}; // [m] above the sea, 0: the ground
    QColor color;
    bool keepIn{}; // to stay in, the others are to stay out of
    QString title;
    int index{};
    bool selected{};

    bool operator==(const Map3DZone &o) const
    {
        return shape == o.shape && coordinate == o.coordinate && radius == o.radius && points == o.points
               && top == o.top && bottom == o.bottom && color == o.color && keepIn == o.keepIn
               && title == o.title && index == o.index && selected == o.selected;
    }
};

// a point of the path flown
struct Map3DTrackPoint
{
    double lat{};
    double lon{};
    float hmsl{}; // [m] above the sea, NaN when it is not known
};

class Map3DScene : public QObject
{
    Q_OBJECT
public:
    explicit Map3DScene(QObject *parent = nullptr)
        : QObject(parent)
    {}

    QList<Map3DLeg> legs;
    QList<Map3DRunway> runways;
    QList<Map3DPoint> points;
    QList<Map3DTaxiway> taxiways;
    // height of the home above the sea [m], NaN when it is not known
    double refHmsl{qQNaN()};

    void set(const QList<Map3DLeg> &l,
             const QList<Map3DRunway> &r,
             const QList<Map3DPoint> &p,
             const QList<Map3DTaxiway> &t,
             double ref)
    {
        legs = l;
        runways = r;
        points = p;
        taxiways = t;
        refHmsl = ref;
        emit changed();
    }

    // The zones are told apart from the rest: they are many triangles, and stay as they are
    // while a waypoint is moved
    QList<Map3DZone> zones;
    void setZones(const QList<Map3DZone> &v)
    {
        if (zones == v)
            return;
        zones = v;
        emit zonesChanged();
    }

    // The path flown by the unit shown. Written by the plugin all the time, whether a view
    // is there or not: a view opened later shows the whole of it
    QList<Map3DTrackPoint> track;
    // it ends where the aircraft is now; not so with a record played: that is the whole flight
    bool trackLive{true};

    void setTrack(const QList<Map3DTrackPoint> &v, bool live)
    {
        track = v;
        trackLive = live;
        emit trackChanged(false);
    }
    void appendTrack(const Map3DTrackPoint &v)
    {
        track.append(v);
        emit trackChanged(true);
    }

signals:
    void changed();
    void zonesChanged();
    // appended: one point more at the end, the others are as they were
    void trackChanged(bool appended);
};
