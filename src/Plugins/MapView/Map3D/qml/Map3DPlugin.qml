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
import QtQuick

import Apx.Common
import Apx.Application

// The 3D map (see Map3DMap.qml) in place of the flat one: over the map itself,
// under its credit and everything else of the mission planner
AppPlugin {
    id: plugin

    readonly property bool shown: fact ? fact.show3d : false

    // the flat map, known when the mission planner is there
    property var flatMap: null
    // what the view shows, told by it while it lives
    property var viewCenter
    property real viewZoom: NaN

    // The plugin itself is given by C++ (Fact::loadQml). It is not taken from apx.tools:
    // this file is loaded before the plugin gets there
    sourceComponent: Component { Map3DMap { map3d: plugin.fact; host: plugin } }

    visible: shown
    z: -0.8

    uiComponent: "missionPlanner"
    onConfigure: {
        parent = ui.missionPlanner
        anchors.fill = parent
        flatMap = ui.map
    }

    // The flat map is under the view: not drawn, and asks no tiles meanwhile.
    // Kept here, not in the view: this item stays, and gives the map back when the view is gone
    Binding {
        target: plugin.flatMap
        property: "visible"
        value: false
        when: plugin.shown && plugin.status === Loader.Ready
        restoreMode: Binding.RestoreBindingOrValue
    }

    // the flat map is left on what the view showed
    onShownChanged: {
        if(shown || !flatMap) return
        if(!viewCenter || !viewCenter.isValid || !isFinite(viewZoom)) return
        flatMap.centerOn(viewCenter)
        flatMap.zoomLevel = Math.max(flatMap.minimumZoomLevel, Math.min(flatMap.maximumZoomLevel, viewZoom))
    }
}
