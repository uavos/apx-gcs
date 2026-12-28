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

// The switch between the flat map and the 3D one: one button in the bottom right corner of
// the main view. A panel that opens in that corner comes under the button and lifts it.
// While the 3D map is shown, a button to its left keeps the view behind the aircraft
AppPlugin {
    id: plugin

    readonly property bool shown: fact ? fact.show3d : false
    property var planner: null

    unloadOnHide: false
    // the map may be made small, with another view in its place
    visible: planner ? planner.showNavigation : false

    readonly property bool follow: fact ? fact.follow : false

    sourceComponent: Component {
        Row {
            spacing: Style.spacing
            IconButton {
                visible: plugin.shown
                iconName: "airplane"
                toolTip: plugin.follow ? qsTr("Free view") : qsTr("Follow the aircraft")
                highlighted: plugin.follow
                onTriggered: plugin.fact.follow = !plugin.follow
            }
            TextButton {
                text: "3D"
                toolTip: plugin.shown ? qsTr("Flat map") : qsTr("3D map")
                highlighted: plugin.shown
                onTriggered: plugin.fact.show3d = !plugin.shown
            }
        }
    }

    uiComponent: "missionPlanner"
    onConfigure: {
        planner = ui.missionPlanner
        ui.main.add(plugin, GroundControl.Layout.Corner)
        if(parent) return
        // a main view of another make, with no place for it: in the corner of what the map fills
        var corner = planner.parent ? planner.parent.parent : null
        if(!corner) return
        parent = corner
        z = 100
        anchors.right = corner.right
        anchors.bottom = corner.bottom
        anchors.margins = Style.spacing * 2
    }
}
