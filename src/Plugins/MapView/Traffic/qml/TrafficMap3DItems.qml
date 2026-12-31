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
import QtPositioning

import Apx.Common

// ADS-B aircraft over the 3D map: the icons of the flat map (TrafficItem.qml), each at its
// altitude, with a line down to the ground under it that tells where over the map it is.
// The info panel on hover, pinned by a click, as on the flat map. The marks are placed by
// the 3D map (ui.map3d, see Map3DPlugin.qml of the Map3D plugin) every time its picture moves
Item {
    id: layer3d

    readonly property var map3d: ui.map3d
    readonly property var view: map3d ? map3d.view : null
    property var traffic: apx.tools.traffic

    readonly property bool shown: traffic.active && view !== null
    readonly property real fs: Style.fontSize*0.8

    visible: shown

    // without a unit the origin is the map center: of the 3D map while it is shown
    Connections {
        target: layer3d.view
        enabled: layer3d.shown
        function onRevisionChanged(){ layer3d.traffic.setMapCenter(layer3d.view.center) }
    }
    onShownChanged: if(shown) traffic.setMapCenter(view.center)

    // the path of the chosen aircraft: a line of the scene, drawn by the 3D map itself
    readonly property var trackPath: traffic.active ? traffic.track : []
    function putTrack(){ if(map3d) map3d.setLine("traffic.track", trackPath, "#00FFFF", 2) }
    onTrackPathChanged: putTrack()
    onMap3dChanged: putTrack()
    Component.onCompleted: putTrack()

    // a click anywhere else (the ground, the sky, a mark of the mission) drops the choice
    Connections {
        target: layer3d.view
        function onClicked()
        {
            layer3d.traffic.selected = ""
            layer3d.traffic.highlighted = ""
        }
        function onMenuRequested()
        {
            layer3d.traffic.selected = ""
            layer3d.traffic.highlighted = ""
        }
    }

    // the terrain under an aircraft is loaded after the aircraft comes: asked again now and then
    property int tick: 0
    Timer {
        interval: 2000
        repeat: true
        running: layer3d.shown
        onTriggered: layer3d.tick++
    }

    Repeater {
        model: layer3d.shown ? layer3d.traffic.aircraft : null
        delegate: Item {
            id: item

            readonly property bool pinned: layer3d.traffic.selected === model.hex
            readonly property bool highlighted: layer3d.traffic.highlighted === model.hex
            readonly property bool showInfo: mouse.containsMouse || pinned

            // colored by the alert level, as on the flat map
            readonly property color levelColor: model.level===2 ? "#FF4C00"
                                              : model.level===1 ? "#FFC800"
                                              : "#00FFFF"

            // The terrain under the aircraft, NaN until it is loaded. An aircraft on the
            // ground, or with no altitude reported, stands on it
            readonly property real ground: {
                layer3d.map3d.revision
                layer3d.tick
                return layer3d.map3d.groundHeight(model.coordinate.latitude, model.coordinate.longitude)
            }
            readonly property bool airborne: !model.onGround && !isNaN(model.altM)
            readonly property real hmsl: airborne ? (isNaN(ground) ? model.altM : Math.max(model.altM, ground))
                                                  : (isNaN(ground) ? 0 : ground)
            readonly property vector3d place: {
                layer3d.map3d.revision
                return layer3d.map3d.project(model.coordinate.latitude, model.coordinate.longitude, hmsl)
            }
            readonly property vector3d foot: {
                layer3d.map3d.revision
                if(!airborne || isNaN(ground))
                    return Qt.vector3d(0, 0, -1)
                return layer3d.map3d.project(model.coordinate.latitude, model.coordinate.longitude, ground)
            }
            // Where the track points on the screen: to a place ahead of the aircraft, so it
            // is right whatever side the camera looks from (the track is true north)
            readonly property real turn: {
                layer3d.map3d.revision
                var ahead = model.coordinate.atDistanceAndAzimuth(Math.max(200, layer3d.view.distance*0.05), model.track)
                var p = layer3d.map3d.project(ahead.latitude, ahead.longitude, hmsl)
                if(p.z <= 0 || (Math.abs(p.x - place.x) < 0.01 && Math.abs(p.y - place.y) < 0.01))
                    return model.track - layer3d.view.bearing
                return Math.atan2(p.x - place.x, place.y - p.y) * 180 / Math.PI
            }

            // our own aircraft (at the unit) is not drawn
            visible: !model.own && place.z > 0
            x: Math.round(place.x)
            y: Math.round(place.y)
            z: showInfo ? 100 : 50

            // down to the ground
            Rectangle {
                readonly property real dx: item.foot.x - item.place.x
                readonly property real dy: item.foot.y - item.place.y
                visible: item.foot.z > 0 && height > icon.height/2
                x: -width/2
                width: 1
                height: Math.sqrt(dx*dx + dy*dy)
                transformOrigin: Item.Top
                rotation: Math.atan2(-dx, dy) * 180 / Math.PI
                color: item.levelColor
                opacity: 0.6
                antialiasing: true
            }

            MaterialIcon {
                id: icon
                anchors.centerIn: parent
                name: model.icon
                size: Style.buttonSize*0.8*model.iconScale
                color: item.levelColor
                rotation: item.turn
                style: Text.Outline
                styleColor: (item.showInfo || item.highlighted) ? "#fff" : "#000"
            }

            // A mouse area, not the handlers of the flat map item: the 3D map under the
            // mark takes the mouse itself, and a click on the mark is not a click on it
            MouseArea {
                id: mouse
                anchors.fill: icon
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                // pin (and highlight everywhere), click again: unpin and drop the highlight
                onClicked: {
                    var hex = (item.pinned || !model.hex) ? "" : model.hex
                    layer3d.traffic.selected = hex
                    layer3d.traffic.highlighted = hex
                }
            }

            TrafficInfo {
                visible: item.showInfo
                anchors.left: icon.right
                anchors.leftMargin: 2
                anchors.verticalCenter: icon.verticalCenter
                aircraft: model
                traffic: layer3d.traffic
                levelColor: item.levelColor
                pinned: item.pinned
                fs: layer3d.fs

                // a click on the pinned panel unpins it
                MouseArea {
                    anchors.fill: parent
                    enabled: item.pinned
                    onClicked: {
                        layer3d.traffic.selected = ""
                        layer3d.traffic.highlighted = ""
                    }
                }
            }
        }
    }
}
