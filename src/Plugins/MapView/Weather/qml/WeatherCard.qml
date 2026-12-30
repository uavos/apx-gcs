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

import "WeatherStyle.js" as WS

// Card of one route point of the wind layer: the wind at the planned altitude against the
// course, drawn and in numbers, and the ground speed it leaves
Rectangle {
    id: card

    property var p              // the route point: roles of the points model
    property bool pinned: false
    property color accent: "#00FFFF"
    property real fs: Style.fontSize*0.9

    readonly property bool hasWind: p && WS.has(p.windSpeed)
    readonly property bool isWaypoint: p && p.waypoint === true
    readonly property color dim: "#9AA7B4"
    readonly property real pad: fs*0.6

    implicitWidth: content.implicitWidth + pad*2
    implicitHeight: content.implicitHeight + pad*1.6
    radius: fs*0.4
    color: "#E6101820"
    border.color: pinned ? "#fff" : Qt.alpha(accent, 0.8)
    border.width: pinned ? 2 : 1

    component Label: Text {
        color: card.dim
        font: apx.font_narrow(card.fs*0.85)
        verticalAlignment: Text.AlignBottom
    }
    component Value: Text {
        color: "#fff"
        font: apx.font_narrow(card.fs, true)
    }

    Column {
        id: content
        anchors.centerIn: parent
        spacing: card.fs*0.4

        // where
        Row {
            spacing: card.fs*0.6
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: title.implicitWidth + card.fs*0.6
                implicitHeight: title.implicitHeight
                radius: 2
                color: card.accent
                Text {
                    id: title
                    anchors.centerIn: parent
                    text: card.p ? (card.isWaypoint ? qsTr("WP") + (card.p.leg+1)
                                                    : qsTr("to WP") + (card.p.leg+1)) : ""
                    color: "#000"
                    font: apx.font_narrow(card.fs, true)
                }
            }
            Value {
                anchors.verticalCenter: parent.verticalCenter
                text: card.p ? WS.km(card.p.dist) + " km   " + WS.num(card.p.altMsl) + " m" : ""
            }
        }

        Text {
            visible: card.p ? card.p.unflyable === true : false
            text: qsTr("Wind is stronger than the airspeed")
            color: WS.bad
            font: apx.font_narrow(card.fs*0.9, true)
        }
        Text {
            visible: card.p && !card.hasWind ? true : false
            text: qsTr("No forecast")
            color: WS.warn
            font: apx.font_narrow(card.fs*0.9, true)
        }

        Row {
            visible: card.hasWind
            spacing: card.fs

            // the course is up: where the wind comes from and where the nose points
            Item {
                id: dial
                anchors.verticalCenter: parent.verticalCenter
                width: card.fs*5
                height: width
                Rectangle {
                    anchors.fill: parent
                    radius: width/2
                    color: "transparent"
                    border.color: "#50ffffff"
                    border.width: 1
                }
                Rectangle {
                    // the course
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height*0.12
                    width: 1
                    height: parent.height*0.76
                    color: "#50ffffff"
                }
                MaterialIcon {
                    // the nose
                    anchors.centerIn: parent
                    name: "navigation"
                    size: dial.width*0.42
                    color: "#fff"
                    rotation: card.hasWind ? card.p.wca : 0
                }
                Item {
                    anchors.fill: parent
                    rotation: card.hasWind ? card.p.windDir - card.p.track : 0
                    MaterialIcon {
                        // from the rim to the centre
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: -height*0.15
                        name: "navigation"
                        size: dial.width*0.32
                        rotation: 180
                        color: card.accent
                    }
                }
            }

            Grid {
                anchors.verticalCenter: parent.verticalCenter
                columns: 2
                columnSpacing: card.fs*0.6
                rowSpacing: 1
                verticalItemAlignment: Grid.AlignBottom

                Label { text: qsTr("WIND") }
                Value {
                    text: card.hasWind ? WS.deg(card.p.windDir) + "  " + WS.num(card.p.windSpeed, 1) + " m/s" : ""
                    color: card.accent
                }

                Label { text: card.hasWind && card.p.headwind < 0 ? qsTr("TAIL") : qsTr("HEAD") }
                Value { text: card.hasWind ? WS.num(Math.abs(card.p.headwind), 1) + " m/s" : "" }

                Label { text: qsTr("CROSS") }
                Value {
                    text: card.hasWind ? WS.num(Math.abs(card.p.crosswind), 1) + " m/s "
                                         + (card.p.crosswind >= 0 ? qsTr("from left") : qsTr("from right")) : ""
                }

                Label { text: qsTr("GROUND SPEED") }
                Value {
                    text: card.hasWind ? WS.num(card.p.gs, 1) + " m/s" : ""
                    color: card.hasWind && card.p.unflyable ? WS.bad : "#fff"
                }
            }
        }
    }
}
