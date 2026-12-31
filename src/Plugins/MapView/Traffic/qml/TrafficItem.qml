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
import QtLocation
import QtPositioning

import Apx.Common

// ADS-B aircraft: icon by category rotated by track,
// info panel on hover, pinned by a click (traffic.selected, the aircraft is highlighted
// in the list and on the radar as well); the white outline (as on hover, no panel) when
// highlighted from the list or the radar (traffic.highlighted)
MapQuickItem {
    id: item

    visible: !model.own // our own aircraft (at the unit) is not drawn

    readonly property var traffic: apx.tools.traffic
    readonly property bool pinned: traffic.selected === model.hex
    readonly property bool highlighted: traffic.highlighted === model.hex
    readonly property bool hovered: hoverHandler.hovered
    readonly property bool showInfo: hovered || pinned

    // our own aircraft (traffic.own) is grey, the others are colored by the alert level
    readonly property color levelColor: model.own ? "#A0A0A0"
                                      : model.level===2 ? "#FF4C00"
                                      : model.level===1 ? "#FFC800"
                                      : "#00FFFF"
    readonly property real fs: Style.fontSize*0.8

    coordinate: model.coordinate
    zoomLevel: 0
    anchorPoint.x: icon.width/2
    anchorPoint.y: icon.height/2
    z: showInfo ? 100 : 50

    readonly property bool nm: traffic.nautical
    function altText(v)
    {
        return traffic.altText(v, nm)
    }

    sourceItem: Item {
        width: icon.width
        height: icon.height

        MaterialIcon {
            id: icon
            name: model.icon
            size: Style.buttonSize*0.8*model.iconScale
            color: levelColor
            rotation: model.track - ui.map.bearing // track is true north, the map can be rotated
            style: Text.Outline
            styleColor: (showInfo || highlighted) ? "#fff" : "#000"
        }

        HoverHandler {
            id: hoverHandler
        }
        TapHandler {
            // the click is taken: it is not a click on the map under the icon, that
            // drops the choice (see TrafficMapItems.qml)
            gesturePolicy: TapHandler.ReleaseWithinBounds
            // pin (and highlight everywhere), click again: unpin and drop the highlight
            onTapped: {
                var hex = (pinned || !model.hex) ? "" : model.hex
                traffic.selected = hex
                traffic.highlighted = hex
            }
        }

        // info panel
        TrafficInfo {
            visible: showInfo
            anchors.left: icon.right
            anchors.leftMargin: 2
            anchors.verticalCenter: icon.verticalCenter
            aircraft: model
            traffic: item.traffic
            levelColor: item.levelColor
            pinned: item.pinned
            fs: item.fs

            // a click on the pinned panel unpins it
            TapHandler {
                gesturePolicy: TapHandler.ReleaseWithinBounds
                onTapped: {
                    traffic.selected = ""
                    traffic.highlighted = ""
                }
            }
        }
    }
}
