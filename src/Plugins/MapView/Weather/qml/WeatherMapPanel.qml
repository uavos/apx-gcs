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

// The panel of the weather layer (see WeatherPanel.qml) in the top right corner of the map,
// over the map controls, while the plugin is enabled
AppPlugin {
    id: plugin

    // The plugin itself is given by C++ (Fact::loadQml). It is not taken from apx.tools:
    // this file is loaded before the plugin gets there
    sourceComponent: Component { WeatherPanel { weather: plugin.fact } }

    visible: fact ? fact.active : false
    z: 60

    uiComponent: "missionPlanner"
    onConfigure: {
        parent = ui.missionPlanner.contentItem
        anchors.top = parent.top
        anchors.right = parent.right
        // the task bar of the main layout hangs over the corner
        anchors.topMargin = Qt.binding(function(){ return Style.buttonSize + Style.spacing*3 })
    }
}
