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
import QtQuick.Controls
import QtPositioning

import Apx.Common
import Apx.Map.Common as MapCommon
import Apx.Map3D

// The 3D map with the marks of the mission items over it
Item {
    id: control

    property var map3d // the Map3D plugin
    property var host  // the item that holds this view, see Map3DPlugin.qml

    // the view itself, for the layers of other plugins (Map3DPlugin.qml)
    readonly property alias view3d: view

    readonly property var map: ui.map
    readonly property var tiles: apx.tools ? apx.tools.location : null

    readonly property var unit: apx.fleet.current
    readonly property var vm: unit ? unit.mandala : null
    readonly property var unitPos: unit ? unit.coordinate : QtPositioning.coordinate()

    // the view is opened on what the flat map shows
    property bool placed: false
    function place()
    {
        if(placed || height < 2 || !map) return
        placed = true
        view.setView(map.center, map.zoomLevel, map.bearing)
    }
    Component.onCompleted: place()
    onHeightChanged: place()

    Map3DView {
        id: view
        anchors.fill: parent

        tileLoader: control.tiles
        scene: control.map3d ? control.map3d.scene : null
        cachePath: control.map3d ? control.map3d.cachePath : ""
        offline: control.tiles ? control.tiles.offline.value : false

        unitCoordinate: control.unitPos
        // a unit that does not know where it is tells zeros
        unitVisible: control.unitPos.isValid && (control.unitPos.latitude !== 0 || control.unitPos.longitude !== 0)
        unitHmsl: control.vm ? control.vm.est.pos.hmsl.value : 0
        unitRoll: control.vm ? control.vm.est.att.roll.value : 0
        unitPitch: control.vm ? control.vm.est.att.pitch.value : 0
        unitYaw: control.vm ? control.vm.est.att.yaw.value : 0

        // the path flown has the colour the flat map draws it with (TravelPath.qml)
        trackColor: control.unit && !control.unit.isReplay && control.unit.telemetry && control.unit.telemetry.active
                    ? MapCommon.Style.cLineGreen
                    : MapCommon.Style.cBlue

        // From behind the aircraft, when the plugin is told so by its button.
        // The view dragged away follows no more: the button is told
        follow: control.map3d && control.map3d.follow ? 2 : 0
        onFollowChanged: {
            if(control.map3d && control.map3d.follow !== (follow !== 0))
                control.map3d.follow = follow !== 0
        }

        // what is shown, for the flat map to be left there
        onRevisionChanged: {
            if(!control.host || !control.placed) return
            control.host.viewCenter = center
            control.host.viewZoom = zoomLevel
            // not started anew: a camera that never rests would never have it told
            if(!areaTimer.running) areaTimer.start()
        }

        // A click on a mark chooses its item. A click on the ground is a click on the flat map
        // there: its tools work as they do, the one chosen to add a mission item adds it,
        // the right button opens the menu
        onClicked: (coordinate, point) => {
            if(!control.map) return
            if(!control.adding) {
                var mark = control.markAt(point)
                if(mark) {
                    if(control.map3d) control.map3d.itemClicked(mark.info.kind, mark.info.index)
                    return
                }
            }
            if(!coordinate.isValid) return
            control.map.mouseClickCoordinate = coordinate
            control.map.clicked(coordinate)
            if(control.map3d) control.map3d.deselectItems()
        }
        onMenuRequested: (coordinate, point) => {
            if(!control.map || !coordinate.isValid) return
            control.map.mouseClickCoordinate = coordinate
            control.map.pressX = point.x
            control.map.pressY = point.y
            control.map.menuRequested()
        }

        // two fingers: closer and farther, around
        PinchHandler {
            target: null
            onScaleChanged: (delta) => { view.distance = view.distance / delta }
            onRotationChanged: (delta) => { view.bearing = view.bearing - delta }
        }
    }

    // What is seen is told to the tiles loader, as the flat map tells it (MapControl.qml):
    // the loader asks the credit of the data there and tells the plugins that load an area.
    // The flat map is hidden meanwhile and tells nothing
    Timer {
        id: areaTimer
        interval: 300
        onTriggered: {
            if(!control.tiles || !control.placed || !view.visible) return
            var r = view.visibleArea()
            if(!r.isValid) return
            control.tiles.setVisibleArea(r.topLeft.latitude, r.topLeft.longitude,
                                         r.bottomRight.latitude, r.bottomRight.longitude,
                                         Math.max(0, Math.floor(view.zoomLevel)))
        }
    }

    // The aircraft from afar is drawn bigger than it is, to be seen at all: a ring tells
    // that this is a mark, not the size of the thing. Gone when the aircraft is close
    Rectangle {
        id: unitRing
        // Told by the view when it or the aircraft moves. Not a binding on the properties of
        // the aircraft: they share one signal, and read while they are set they make a loop
        property vector4d mark: Qt.vector4d(0, 0, -1, 1)
        function place() { mark = view.unitMark() }
        Component.onCompleted: place()
        Connections {
            target: view
            function onRevisionChanged() { unitRing.place() }
            function onUnitChanged() { unitRing.place() }
        }
        readonly property real size: Math.round(control.fontSize * 2.6)
        visible: mark.z > 0 && opacity > 0
        // from twice as big as it is, fully at four times
        opacity: Math.max(0, Math.min(1, (mark.w - 2) / 2))
        x: Math.round(mark.x - width / 2)
        y: Math.round(mark.y - height / 2)
        width: size
        height: size
        radius: size / 2
        antialiasing: true
        color: "#30ffffff"
        border.width: 2
        border.color: "#ffffff"
        Rectangle {
            anchors.fill: parent
            anchors.margins: -1
            radius: width / 2
            antialiasing: true
            color: "transparent"
            border.width: 1
            border.color: "#80000000"
        }
    }

    // Marks of the waypoints, runways, taxiways, zones and points, where they are seen: the squares of the flat map,
    // of its size. A click chooses the item, one more opens it. The item chosen is moved by
    // its mark: a waypoint at its altitude, the others over the ground. The white marks of
    // a runway are its end and the start of its approach: they turn it and make them longer
    readonly property var labels: view.labels
    // a tool of the flat map is chosen to add items: clicks are for it, as on the flat map
    readonly property bool adding: map && map.selectedTool ? true : false
    readonly property real fontSize: map && map.fontSize ? map.fontSize : Style.fontSize

    function markAt(point)
    {
        var found = null
        for(var i = 0; i < marks.count; ++i) {
            var m = marks.itemAt(i)
            if(!m || !m.visible || !m.contains(m.mapFromItem(view, point.x, point.y))) continue
            if(!found || m.z > found.z) found = m
        }
        return found
    }

    Repeater {
        id: marks
        model: control.labels.length
        delegate: Item {
            id: label

            required property int index
            readonly property var info: control.labels[index] || ({})
            readonly property string kind: info.kind || ""
            // the handles of a runway are white, as on the flat map
            readonly property bool handle: kind === "rwe" || kind === "rwa"
            readonly property bool selected: info.selected === true
            // marked by a check of the mission: the ground is too close, a zone not to fly in
            readonly property bool alarmed: info.alarm === true
            readonly property string title: kind === "rwa"
                                            ? (info.approach > 0 ? apx.distanceToString(info.approach) : "H----")
                                            : (info.title || "")
            readonly property vector3d place: {
                view.revision
                if(info.lat === undefined) return Qt.vector3d(0, 0, -1)
                return view.project(info.lat, info.lon, info.hmsl)
            }
            // While dragged, under the cursor: the mission follows a moment later.
            // The start of the approach stays on the line of its runway
            property bool dragging: false
            property point dragPoint
            readonly property bool held: dragging && kind !== "rwa"

            visible: place.z > 0
            width: square.width
            height: square.height
            x: Math.round((held ? dragPoint.x : place.x) - width / 2)
            y: Math.round((held ? dragPoint.y : place.y) - height / 2)
            z: dragging ? 4 : selected && !handle ? 3 : handle ? 1 : 2

            Rectangle {
                anchors.centerIn: parent
                visible: label.alarmed
                width: square.width + 10
                height: square.height + 10
                antialiasing: true
                border.width: 2
                border.color: "#FF0000"
                radius: height / 10
                color: "#FF0000"
                opacity: 0.8
            }
            // the item is chosen
            Rectangle {
                anchors.centerIn: parent
                visible: label.selected && !label.handle
                width: square.width + 10
                height: square.height + 10
                antialiasing: true
                border.width: 2
                border.color: "#FFFFFF"
                radius: height / square.radiusFactor
                color: "#50FFFFFF"
                opacity: ui.effects ? 0.6 : 1
            }
            MapCommon.MapText {
                id: square
                square: true
                radiusFactor: 10
                horizontalAlignment: Text.AlignHCenter
                font: apx.font_narrow(control.fontSize)
                text: label.title
                color: label.handle ? "white"
                     : label.alarmed ? "#ffdead"
                     : label.kind === "wp" ? MapCommon.Style.cWaypoint
                     : label.kind === "rw" ? MapCommon.Style.cRunway
                     : label.kind === "tw" ? MapCommon.Style.cTaxiway
                     : label.kind === "geo" && label.info.color ? label.info.color
                                           : MapCommon.Style.cPoint
                textColor: label.alarmed ? "#ff0000" : label.handle || label.kind === "wp" ? "black" : "white"
            }
            MouseArea {
                id: markArea
                anchors.fill: parent
                enabled: !control.adding
                hoverEnabled: enabled
                cursorShape: Qt.PointingHandCursor
                preventStealing: true

                property point pressPoint
                property bool moved: false

                // The mission is told where its item is dragged to some thirty times in
                // a second, not with every move of the mouse: each time it finds its paths
                // and checks them anew. The mark itself keeps under the cursor
                property var pending: null
                function commit()
                {
                    if(!pending || !control.map3d) return
                    var c = pending
                    pending = null
                    control.map3d.itemMoved(label.kind, label.info.index, c)
                }
                Timer {
                    id: moveTimer
                    interval: 33
                    onTriggered: markArea.commit()
                }

                // An item not chosen is not held by its mark: the view under it is dragged
                // and tells the click, see markAt()
                onPressed: (mouse) => {
                    if(!label.selected) {
                        mouse.accepted = false
                        return
                    }
                    pressPoint = mapToItem(control, mouse.x, mouse.y)
                    moved = false
                }
                onPositionChanged: (mouse) => {
                    if(!pressed) return
                    var p = mapToItem(control, mouse.x, mouse.y)
                    if(!moved && Math.abs(p.x - pressPoint.x) + Math.abs(p.y - pressPoint.y) < 6) return
                    moved = true
                    label.dragPoint = p
                    label.dragging = true
                    var c = label.kind === "wp" ? view.coordinateAtLevel(p.x, p.y, label.info.hmsl)
                                                : view.coordinateAt(p.x, p.y)
                    if(!c.isValid) return
                    pending = c
                    if(!moveTimer.running) moveTimer.start()
                }
                onReleased: {
                    moveTimer.stop()
                    commit()
                    label.dragging = false
                }
                onCanceled: {
                    moveTimer.stop()
                    pending = null
                    label.dragging = false
                }
                onClicked: {
                    if(!moved && control.map3d)
                        control.map3d.itemClicked(label.kind, label.info.index)
                }
            }
        }
    }

    // Where the north is. A click turns the view to it, one more looks straight down
    Item {
        id: compass
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: Style.buttonSize * 1.5
        anchors.rightMargin: Style.spacing * 2
        width: Math.round(Style.buttonSize * 1.3)
        height: width
        opacity: compassArea.containsMouse ? 1 : 0.85

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            antialiasing: true
            color: "#a0101418"
            border.width: 1
            border.color: "#60ffffff"
        }
        Item {
            anchors.fill: parent
            rotation: -view.bearing
            // the needle: red to the north
            Canvas {
                id: needle
                anchors.centerIn: parent
                width: Math.round(parent.width * 0.26)
                height: Math.round(parent.height * 0.62)
                onPaint: {
                    var c = getContext("2d")
                    c.reset()
                    c.fillStyle = "#e53935"
                    c.beginPath(); c.moveTo(width / 2, 0); c.lineTo(width, height / 2); c.lineTo(0, height / 2); c.closePath(); c.fill()
                    c.fillStyle = "#eceff1"
                    c.beginPath(); c.moveTo(width / 2, height); c.lineTo(width, height / 2); c.lineTo(0, height / 2); c.closePath(); c.fill()
                }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 1
                font: apx.font_narrow(compass.height * 0.2)
                color: "#fff"
                text: "N"
            }
        }
        MouseArea {
            id: compassArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if(Math.abs(view.bearing) > 0.5 && Math.abs(view.bearing - 360) > 0.5) view.bearing = 0
                else view.tilt = view.tilt > 1 ? 0 : 60
            }
        }
    }
    // the course looked along and the tilt of the view, under the compass
    Text {
        anchors.top: compass.bottom
        anchors.horizontalCenter: compass.horizontalCenter
        anchors.topMargin: 2
        font: apx.font_narrow(Style.buttonSize * 0.36)
        color: "#fff"
        style: Text.Outline
        styleColor: "#80000000"
        text: ("00" + Math.round(view.bearing) % 360).slice(-3) + "\u00B0  " + Math.round(view.tilt) + "\u00B0"
    }

    BusyIndicator {
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: Style.buttonSize * 1.5
        width: Style.buttonSize
        height: width
        running: view.loading
        visible: running
    }

    // the heights are open data, shown with their source
    Text {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.leftMargin: Style.spacing
        anchors.bottomMargin: 1
        visible: view.relief
        font: apx.font_narrow(Style.buttonSize * 0.38)
        color: "#fff"
        style: Text.Outline
        styleColor: "#80000000"
        text: qsTr("Terrain: Mapzen, AWS Open Data")
    }
}
