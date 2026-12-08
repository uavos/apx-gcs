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

import Apx.Common

// Traffic list (see TrafficPlugin.qml): the red (a conflict within the time) by the
// time, then the yellow (the reach volumes overlap), then the rest nearest first.
// The panel registers itself as a viewer while it is visible: the traffic is requested
// and processed only for somebody looking (the radar panel and the 3D window register too)
Rectangle {
    id: view

    property var traffic: apx.tools.traffic
    readonly property real fs: Style.fontSize*0.8

    // a viewer while shown (the panel is unloaded when another one is in front)
    Component.onCompleted: traffic.setViewer("list", visible)
    Component.onDestruction: traffic.setViewer("list", false)
    onVisibleChanged: traffic.setViewer("list", visible)

    // columns: icon, GNSS alt, BARO alt, distance, bearing, tau
    readonly property real wIcon: fs*1.4
    readonly property real wAlt: fs*4.5
    readonly property real wDist: fs*4.5
    readonly property real wBrg: fs*3
    readonly property real wTau: fs*3

    // the units follow the plugin item, toggled by the button in the header
    readonly property bool nm: traffic.nautical
    function altText(v)
    {
        return traffic.altText(v, nm)
    }

    border.width: 0
    color: "#000"

    // no internet: the message instead of the list, requests go on in background
    Row {
        id: offline
        visible: traffic.offline
        anchors.centerIn: parent
        spacing: view.height*0.08
        readonly property real h: Math.min(view.height, view.width*0.3)
        readonly property color c: "#FFC800"
        MaterialIcon {
            anchors.verticalCenter: parent.verticalCenter
            name: "wifi-off"
            size: offline.h*0.5
            color: offline.c
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            Text {
                text: qsTr("OFFLINE")
                color: offline.c
                font: apx.font_narrow(offline.h*0.36, true)
            }
            Text {
                text: qsTr("No internet connection")
                color: "#aaa"
                font: apx.font_narrow(offline.h*0.14)
            }
        }
    }

    // header: count and error, the units button at the right
    Text {
        id: header
        visible: !traffic.offline
        anchors.left: parent.left
        anchors.right: unitsButton.left
        anchors.top: parent.top
        anchors.margins: Style.spacing
        text: qsTr("Traffic") + "  " + list.count
              + (traffic.unitAltSrc ? "  " + traffic.unitAltSrc + " " + traffic.altText(traffic.unitAltM, nm) : "")
              + (traffic.status ? "  " + traffic.status : "")
        color: traffic.status ? "#FF4C00" : "#fff"
        font: apx.font_narrow(fs, true)
        elide: Text.ElideRight
    }
    // the units: nautical (NM, ft) or metric (km, m), a quick switch
    TextButton {
        id: unitsButton
        visible: !traffic.offline
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Style.spacing/2
        size: Style.buttonSize*0.6
        text: nm ? "NM" : "km"
        toolTip: nm ? qsTr("Nautical units, switch to metric") : qsTr("Metric units, switch to nautical")
        textColor: nm ? "#FFC800" : "#ccc"
        onTriggered: traffic.nautical = !nm
    }

    // column titles
    Row {
        id: columns
        visible: !traffic.offline
        anchors.left: parent.left
        anchors.top: header.bottom
        anchors.leftMargin: Style.spacing*2
        anchors.rightMargin: Style.spacing
        spacing: fs*0.5
        Item { width: wIcon; height: 1 }
        Text { width: wAlt; text: "GNSS"; color: "#888"; font: apx.font_narrow(fs) }
        Text { width: wAlt; text: "BARO"; color: "#888"; font: apx.font_narrow(fs) }
        Text { width: wDist; text: qsTr("Dist"); color: "#888"; font: apx.font_narrow(fs) }
        Text { width: wBrg; text: qsTr("Brg"); color: "#888"; font: apx.font_narrow(fs) }
        Text { width: wTau; text: qsTr("Tau"); color: "#888"; font: apx.font_narrow(fs) }
    }

    ListView {
        id: list
        visible: !traffic.offline
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: columns.bottom
        anchors.bottom: parent.bottom
        anchors.margins: Style.spacing
        clip: true
        model: traffic.aircraftSorted
        spacing: 1
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        currentIndex: -1
        keyNavigationEnabled: false

        ScrollBar.vertical: ScrollBar {
            width: Style.buttonSize/4
            policy: list.contentHeight > list.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }

        delegate: Rectangle {
            width: list.width - Style.buttonSize/4
            height: fs*1.4
            // our own aircraft (at the unit, model.own) is a grey row, the others are colored by the alert level
            color: model.own ? "#30808080"
                 : model.level===2 ? "#40FF4C00" : "transparent"
            // highlighted: a thin white frame
            border.color: "#fff"
            border.width: traffic.highlighted===model.hex ? 1 : 0
            radius: 2

            readonly property color c: model.own ? "#A0A0A0"
                                     : model.level===2 ? "#FF4C00"
                                     : model.level===1 ? "#FFC800"
                                     : "#fff"

            Row {
                anchors.fill: parent
                anchors.leftMargin: Style.spacing
                spacing: fs*0.5
                // category icon rotated by track, as on the map
                Item {
                    width: wIcon
                    height: parent.height
                    MaterialIcon {
                        anchors.centerIn: parent
                        name: model.icon
                        size: fs*1.2
                        color: c
                        rotation: model.track
                    }
                }
                Text { width: wAlt; text: altText(model.altGeomM); color: c; font: apx.font_narrow(fs); anchors.verticalCenter: parent.verticalCenter }
                Text { width: wAlt; text: model.onGround ? "GND" : altText(model.altBaroM); color: c; font: apx.font_narrow(fs); anchors.verticalCenter: parent.verticalCenter }
                Text { width: wDist; text: traffic.distText(model.distKm, nm); color: "#aaa"; font: apx.font_narrow(fs); anchors.verticalCenter: parent.verticalCenter }
                Text { width: wBrg; text: ("00"+Math.round(model.brg)).slice(-3)+"°"; color: "#aaa"; font: apx.font_narrow(fs); anchors.verticalCenter: parent.verticalCenter }
                // time to the proximity zone around the unit, s (the sort order)
                Text { width: wTau; text: isFinite(model.tauS) ? Math.round(model.tauS)+" s" : "---"; color: model.level>0 ? c : "#aaa"; font: apx.font_narrow(fs); anchors.verticalCenter: parent.verticalCenter }
            }

            // click: highlight the aircraft (on the map, the radar and here, click again to
            // drop) and center the map on it; the info panel is on hover on the map, a panel
            // pinned on the map is unpinned
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    traffic.selected = ""
                    traffic.highlighted = (traffic.highlighted===model.hex || model.own) ? "" : model.hex
                    ui.map.showCoordinate(model.coordinate)
                }
            }
        }
    }
}
