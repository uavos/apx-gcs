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

import Apx.Application

// 3D map layer: the aircraft over the 3D map (see TrafficMap3DItems.qml), while the Map3D
// plugin is there. That plugin gives the place, ui.map3d; what is drawn in it is drawn here
AppPlugin {
    id: plugin
    sourceComponent: Component { TrafficMap3DItems { } }

    uiComponent: "map3d"
    onConfigure: {
        parent = ui.map3d
        anchors.fill = parent
    }
}
