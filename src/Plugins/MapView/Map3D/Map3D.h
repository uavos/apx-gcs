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

#include "Map3DScene.h"

#include <Fact/Fact.h>
#include <QtCore>

class Unit;
class MissionItem;
class MissionGroup;

// The map in 3D: the ground with its relief under the tiles of the map chosen,
// the mission and the aircraft over it. Shown in place of the flat map, see Map3DView.
// Switched with its button over the map: there is nothing of it in the menus.
class Map3D : public Fact
{
    Q_OBJECT

    // for the views in QML
    Q_PROPERTY(QObject *scene READ scene CONSTANT)
    Q_PROPERTY(QString cachePath READ cachePath CONSTANT)
    // the 3D view is shown in place of the flat map
    Q_PROPERTY(bool show3d READ show WRITE setShow NOTIFY showChanged)
    // the view keeps behind the aircraft
    Q_PROPERTY(bool follow READ follow WRITE setFollow NOTIFY followChanged)

public:
    explicit Map3D(Fact *parent = nullptr);

    QObject *scene() const { return m_scene; }
    QString cachePath() const;
    bool show() const { return m_show; }
    void setShow(bool v);
    bool follow() const { return m_follow; }
    void setFollow(bool v);

    // Mission items by their names in the view: kind is wp, rw, poi, tw or geo, index is of the item
    // in its list; rwe and rwa are the end of a runway and the start of its approach.
    // Clicked: chosen, and opened when chosen already
    Q_INVOKABLE void itemClicked(const QString &kind, int index);
    // dragged to another place
    Q_INVOKABLE void itemMoved(const QString &kind, int index, const QGeoCoordinate &coordinate);
    Q_INVOKABLE void deselectItems();

signals:
    void showChanged();
    void followChanged();
    // an item of the mission is chosen, on the map or anywhere else: told to a plugin that
    // has a choice of its own
    void itemSelected();

private:
    Map3DScene *m_scene;
    bool m_show{};
    bool m_follow{};

    // the mission of the unit chosen, read anew a moment after it changes
    QPointer<Unit> m_unit;
    QObject *m_watcher{};
    QTimer m_rebuildTimer;
    QTimer m_zonesTimer;
    void bindUnit();
    void rebuild();
    void rebuildZones();
    MissionGroup *group(const QString &kind) const;
    MissionItem *item(const QString &kind, int index) const;
    void select(MissionItem *it);

    // The paths flown, of every unit, written from the start of the program: the view is
    // made when it is looked at, and shows what was flown before that too.
    // A path too long is made coarser, not shorter
    struct Track
    {
        QList<Map3DTrackPoint> points;
        double step{}; // [m] between the points
    };
    QHash<Unit *, Track> m_tracks;
    void watchUnit(Unit *unit);
    void trackUnit(Unit *unit);
    void trackPath(Unit *unit);
};
