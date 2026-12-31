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

// The panel of the weather layer (see WeatherPanel.qml): one of the panels of the main
// layout, as the charts are. It stands in their column at the right side of the window, the
// map keeps clear of it, and it has a button in the task bar. It opens when the weather is
// switched on and is gone with it; the button hides it while the layer stays on the map
AppPlugin {
    id: plugin

    // The plugin itself is given by C++ (Fact::loadQml). It is not taken from apx.tools:
    // this file is loaded before the plugin gets there
    sourceComponent: Component { WeatherPanel { weather: plugin.fact } }

    // no button in the task bar while the weather is off
    enabled: fact ? fact.active : false
    property bool placed: false
    onEnabledChanged: if(placed) active = enabled

    uiComponent: "main"
    onConfigure: {
        ui.main.add(plugin, GroundControl.Layout.Main)
        if(!parent) {
            // a main view of another make, with no place for panels: over its top right corner
            if(!ui.main.parent) return
            parent = ui.main
            z = 60
            anchors.top = parent.top
            anchors.right = parent.right
            anchors.margins = Style.spacing*2
            // the task bar hangs over the corner
            anchors.topMargin = Qt.binding(function(){ return Style.buttonSize + Style.spacing*3 })
            unloadOnHide = false
            visible = Qt.binding(function(){ return plugin.enabled })
        }
        placed = true
        active = enabled
    }
}
