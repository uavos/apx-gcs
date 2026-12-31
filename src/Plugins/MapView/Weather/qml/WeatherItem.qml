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

import "WeatherStyle.js" as WS

// One route point of the wind layer: an arrow where the wind at the planned altitude blows
// to, in the colour of its speed, with the streaks running through it.
// The card of the point (WeatherCard.qml) is shown on hover, a click pins it (weather.selected)
MapQuickItem {
    id: point

    readonly property var weather: apx.tools.weather
    readonly property var map: ui.map

    // the model data is undefined while the delegate is created or destroyed (model reset),
    // a removed delegate gets index -1 (and must not match selected == -1)
    readonly property bool valid: index >= 0 && model.coordinate !== undefined && model.track !== undefined
    readonly property bool isWaypoint: valid && model.waypoint === true
    readonly property bool pinned: valid && weather.selected >= 0 && weather.selected === index
    readonly property bool showInfo: valid && (hoverHandler.hovered || pinned)

    readonly property bool hasWind: valid && WS.has(model.windSpeed)
    readonly property color pointColor: !valid ? WS.none
                                               : (model.unflyable ? WS.bad : WS.scaleColor(WS.Wind, model.windSpeed))

    // the streaks do not run while the interface animations are switched off
    readonly property bool lively: ui.smooth !== false

    readonly property real fs: Style.fontSize*0.85
    readonly property real iconSize: Style.buttonSize*(isWaypoint ? 0.7 : 0.5)

    visible: valid
    coordinate: valid ? model.coordinate : QtPositioning.coordinate()
    zoomLevel: 0
    anchorPoint.x: iconSize/2
    anchorPoint.y: iconSize/2
    z: showInfo ? 100 : (isWaypoint ? 41 : 40)

    sourceItem: Item {
        id: marker
        width: iconSize
        height: iconSize

        // course on the screen, clockwise from up: the card stands to the right of the
        // route line (perpendicular to the course), so the line does not cross it
        readonly property real a: ((valid ? model.track : 0) - (map.bearing || 0)) * Math.PI / 180
        readonly property real px: Math.cos(a)
        readonly property real py: Math.sin(a)
        // top left corner of a box of the size, clear of the icon
        function boxX(w, h) { return width/2 + px*(iconSize/2 + 4 + (w/2)*Math.abs(px) + (h/2)*Math.abs(py)) - w/2 }
        function boxY(w, h) { return height/2 + py*(iconSize/2 + 4 + (w/2)*Math.abs(px) + (h/2)*Math.abs(py)) - h/2 }

        // the arrow points where the wind blows to, the streaks run through it
        Item {
            id: windMark
            anchors.centerIn: parent
            width: iconSize
            height: iconSize
            visible: hasWind
            rotation: hasWind ? model.windDir + 180 - (map.bearing || 0) : 0
            Loader {
                anchors.centerIn: parent
                active: hasWind && lively
                sourceComponent: WeatherFlow {
                    speed: model.windSpeed
                    color: Qt.lighter(pointColor, 1.25)
                    size: iconSize
                }
            }
            MaterialIcon {
                anchors.centerIn: parent
                name: "navigation"
                size: iconSize
                color: pointColor
                style: Text.Outline
                styleColor: "#80000000"
            }
        }
        // no forecast: a dot
        Rectangle {
            anchors.centerIn: parent
            visible: valid && !hasWind
            width: Math.round(iconSize*0.3)
            height: width
            radius: width/2
            color: pointColor
            border.color: "#80000000"
            border.width: 1
        }

        HoverHandler {
            id: hoverHandler
        }
        TapHandler {
            onTapped: if(valid) weather.selected = pinned ? -1 : index
        }

        // the card, exists only while shown
        Loader {
            active: showInfo
            x: marker.boxX(width, height)
            y: marker.boxY(width, height)
            sourceComponent: WeatherCard {
                p: model
                pinned: point.pinned
                accent: pointColor
                fs: point.fs
                TapHandler {
                    onTapped: weather.selected = -1
                }
            }
        }
    }
}
