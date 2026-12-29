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

import "WeatherStyle.js" as WS

// The panel of the route weather over the map: the layer buttons, the departure time and
// what the chosen layer has to say, nothing of the other layers.
//   Wind           the scale of the arrows on the map, the wind against the course and the
//                  time of the flight with it
//   Clouds         the cloud cover by the altitudes along the route (WeatherSection.qml)
//   Temperature    the temperature by the altitudes along the route
//   Precipitation  the scale of the picture over the map and the precipitation on the route
Rectangle {
    id: panel

    property var weather: apx.tools.weather
    readonly property var s: weather.summary
    readonly property bool hasRoute: s.distance !== undefined
    readonly property bool hasForecast: hasRoute && s.forecast === true
    readonly property var start: (hasForecast && s.start) ? s.start : null
    readonly property int shown: weather.shownLayer
    readonly property bool charted: shown === WS.Clouds || shown === WS.Temperature
    readonly property var warnings: (hasForecast && s.warnings && s.warnings[shown]) ? s.warnings[shown] : []

    // the aircraft for the charts
    readonly property var unit: apx.fleet ? apx.fleet.current : null
    readonly property real planeLat: unit ? unit.coordinate.latitude : 0
    readonly property real planeLon: unit ? unit.coordinate.longitude : 0
    readonly property real planeAlt: {
        var m = unit ? unit.mandala : null
        return (m && m.est && m.est.pos && m.est.pos.hmsl) ? m.est.pos.hmsl.value : 0
    }

    property bool collapsed: false

    readonly property real fs: Style.fontSize*0.9
    readonly property real pad: fs*0.7
    readonly property color dim: "#9AA7B4"
    readonly property var layerNames: [qsTr("Wind"), qsTr("Clouds"), qsTr("Temperature"), qsTr("Precipitation")]
    // PrecipKind
    readonly property var kindNames: [qsTr("rain"), qsTr("snow"), qsTr("sleet"), qsTr("thunderstorm")]

    implicitWidth: Style.buttonSize*(charted && hasForecast && !collapsed ? 18 : 11)
    implicitHeight: content.implicitHeight + pad*1.6
    radius: fs*0.5
    color: "#E6101820"
    border.color: "#40ffffff"
    border.width: 1

    // the map under the panel is not dragged or zoomed through it
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onWheel: (wheel) => wheel.accepted = true
    }

    component Label: Text {
        color: panel.dim
        font: apx.font_narrow(panel.fs*0.85)
        verticalAlignment: Text.AlignBottom
    }
    component Value: Text {
        color: "#fff"
        font: apx.font_narrow(panel.fs, true)
        width: Math.min(implicitWidth, panel.width - panel.pad*2 - panel.fs*5.5)
        elide: Text.ElideRight
    }
    component Note: Text {
        width: content.width
        color: panel.dim
        wrapMode: Text.Wrap
        font: apx.font_narrow(panel.fs*0.85)
    }
    component Rows: Grid {
        columns: 2
        columnSpacing: panel.fs*0.6
        rowSpacing: 2
        verticalItemAlignment: Grid.AlignBottom
    }
    component RoundButton: Rectangle {
        id: rb
        property string icon
        property bool checked: false
        property bool active: true
        signal clicked()
        implicitWidth: panel.fs*2.1
        implicitHeight: implicitWidth
        radius: width/2
        color: checked ? "#fff" : (rbArea.containsMouse && active ? "#40ffffff" : "#18ffffff")
        opacity: active ? 1 : 0.35
        MaterialIcon {
            anchors.centerIn: parent
            name: rb.icon
            size: panel.fs*1.4
            color: rb.checked ? "#101820" : "#fff"
        }
        MouseArea {
            id: rbArea
            anchors.fill: parent
            hoverEnabled: true
            onClicked: if(rb.active) rb.clicked()
        }
    }
    // the colours of the layer with their values
    component Legend: Row {
        id: legend
        readonly property var stops: WS.scales[panel.shown] || []
        spacing: 0
        Repeater {
            model: legend.stops.length
            Column {
                readonly property var stop: legend.stops[index]
                width: (content.width - legendUnits.implicitWidth) / Math.max(1, legend.stops.length)
                spacing: 1
                Rectangle {
                    width: parent.width
                    height: panel.fs*0.35
                    color: stop ? stop[1] : "transparent"
                }
                Text {
                    text: stop ? stop[0] : ""
                    color: panel.dim
                    font: apx.font_narrow(panel.fs*0.8)
                }
            }
        }
        Text {
            id: legendUnits
            leftPadding: panel.fs*0.4
            text: WS.units[panel.shown] || ""
            color: panel.dim
            font: apx.font_narrow(panel.fs*0.8)
        }
    }
    // the chart of the layer with the values under the mouse
    component Section: Column {
        width: content.width
        spacing: panel.fs*0.3
        WeatherSection {
            id: sectionChart
            width: parent.width
            height: Style.buttonSize*8
            fs: panel.fs
            mode: panel.shown
            section: panel.weather.airSection
            mission: panel.unit ? panel.unit.mission : null
            weather: panel.weather
            planeLat: panel.planeLat
            planeLon: panel.planeLon
            planeAlt: panel.planeAlt
            // the place is marked on the map
            onPointingChanged: mark()
            onPointedLatChanged: mark()
            onPointedLonChanged: mark()
            function mark()
            {
                panel.weather.cursor = pointing ? QtPositioning.coordinate(pointedLat, pointedLon)
                                                : QtPositioning.coordinate()
            }
            Component.onDestruction: panel.weather.cursor = QtPositioning.coordinate()
        }
        Legend { }
        Text {
            width: parent.width
            text: sectionChart.readout
            visible: text !== ""
            color: "#fff"
            elide: Text.ElideRight
            font: apx.font_narrow(panel.fs*0.9, true)
        }
        Note {
            visible: sectionChart.readout === ""
            text: panel.shown === WS.Temperature
                  ? qsTr("White line: the planned altitude. Dashes: the 0 °C level. Point the chart for the values")
                  : qsTr("White line: the planned altitude. Dashes: the cloud base. Point the chart for the values")
        }
    }

    Component {
        id: windLayer
        Column {
            width: content.width
            spacing: panel.fs*0.45
            Legend { }
            Rows {
                Label { text: qsTr("WIND") }
                Value {
                    text: WS.num(panel.s.windMin) + "..." + WS.num(panel.s.windMax) + " m/s " + qsTr("at the planned altitude")
                    color: WS.scaleColor(WS.Wind, panel.s.windMax)
                }

                Label { text: panel.s.headwindMax > 0 ? qsTr("HEAD") : qsTr("TAIL") }
                Value {
                    text: qsTr("up to") + " " + WS.num(Math.abs(panel.s.headwindMax > 0 ? panel.s.headwindMax
                                                                                       : panel.s.headwindMin), 1)
                          + " m/s    " + qsTr("cross up to") + " " + WS.num(panel.s.crosswindMax, 1) + " m/s"
                }

                Label { text: qsTr("FLIGHT") }
                Value {
                    readonly property real late: panel.s.time - panel.s.timeStill
                    text: WS.km(panel.s.distance) + " km   " + WS.duration(panel.s.time)
                          + (Math.abs(late) >= 1 ? "   (" + (late > 0 ? "+" : "-") + WS.duration(Math.abs(late)) + " "
                                                   + qsTr("by the wind") + ")" : "")
                    color: late >= 30 ? WS.note : (late <= -30 ? WS.good : "#fff")
                }

                Label { text: qsTr("START"); visible: panel.start !== null }
                Value {
                    visible: panel.start !== null
                    text: panel.start ? WS.deg(panel.start.windDir) + " " + WS.num(panel.start.windSpeed, 1) + " m/s   "
                                        + qsTr("gusts") + " " + WS.num(panel.start.gusts) + " m/s"
                                      : ""
                }
            }
            Note { text: qsTr("Arrows on the route: where the wind blows. Point one for the wind against the course") }
        }
    }
    Component {
        id: cloudLayer
        Section { }
    }
    Component {
        id: temperatureLayer
        Column {
            width: content.width
            spacing: panel.fs*0.45
            Section { }
            Rows {
                Label { text: qsTr("ROUTE") }
                Value {
                    text: WS.signed(panel.s.tempMin) + "..." + WS.signed(panel.s.tempMax) + " °C "
                          + qsTr("at the planned altitude")
                }

                Label { text: qsTr("0 °C") }
                Value { text: qsTr("from") + " " + WS.num(Math.round(panel.s.freezingMin/10)*10) + " m" }

                Label { text: qsTr("START"); visible: panel.start !== null }
                Value {
                    visible: panel.start !== null
                    text: panel.start ? WS.signed(panel.start.temp) + " °C " + qsTr("on the ground") : ""
                }
            }
        }
    }
    Component {
        id: precipitationLayer
        Column {
            id: rainColumn
            width: content.width
            spacing: panel.fs*0.45
            readonly property var rain: panel.weather.rain
            Legend { }
            Rows {
                Label { text: qsTr("ROUTE") }
                Value {
                    text: panel.s.precipMax >= 0.1
                          ? (panel.kindNames[panel.s.precipKind] || "") + " " + qsTr("up to") + " "
                            + WS.num(panel.s.precipMax, 1) + " mm/h   " + qsTr("probability") + " "
                            + WS.num(panel.s.precipProbMax) + " %"
                          : qsTr("dry") + "   " + qsTr("probability") + " " + WS.num(panel.s.precipProbMax) + " %"
                    color: panel.s.precipMax >= 0.1 ? WS.scaleColor(WS.Precipitation, panel.s.precipMax) : "#fff"
                }

                Label { text: qsTr("AROUND") }
                Value {
                    text: rainColumn.rain.size === undefined
                          ? (rainColumn.rain.error ? rainColumn.rain.error : qsTr("loading the map picture"))
                          : (rainColumn.rain.max >= 0.1 ? (panel.kindNames[rainColumn.rain.maxKind] || "") + " "
                                                           + qsTr("up to") + " " + WS.num(rainColumn.rain.max, 1) + " mm/h"
                                                         : qsTr("dry"))
                    color: rainColumn.rain.size === undefined && rainColumn.rain.error ? WS.warn : "#fff"
                }
            }
            Note {
                text: qsTr("On the map: precipitation at the departure time inside the frame. Streaks are rain, flakes are snow, a bolt is a thunderstorm")
            }
        }
    }

    Column {
        id: content
        x: panel.pad
        y: panel.pad*0.8
        width: panel.width - panel.pad*2
        spacing: panel.fs*0.45

        // header: a click folds the panel
        Item {
            width: parent.width
            height: headerRow.implicitHeight
            Row {
                id: headerRow
                spacing: panel.fs*0.4
                MaterialIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: WS.icons[panel.shown] || "weather-partly-cloudy"
                    size: panel.fs*1.5
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("ROUTE WEATHER") + ": " + (panel.layerNames[panel.shown] || "")
                    color: "#fff"
                    font: apx.font_narrow(panel.fs, true)
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: panel.hasForecast
                    text: qsTr("forecast of") + " " + WS.clock(panel.s.forecastMs)
                    color: panel.dim
                    font: apx.font_narrow(panel.fs*0.85)
                }
            }
            MaterialIcon {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                name: panel.collapsed ? "chevron-down" : "chevron-up"
                size: panel.fs*1.5
                color: panel.dim
            }
            MouseArea {
                anchors.fill: parent
                onClicked: panel.collapsed = !panel.collapsed
            }
        }

        // nothing to show: the reason
        Text {
            width: parent.width
            visible: !panel.hasForecast
            text: (panel.hasRoute && panel.s.error) ? panel.s.error : (weather.status || qsTr("Waiting for the forecast"))
            color: WS.warn
            wrapMode: Text.Wrap
            font: apx.font_narrow(panel.fs)
        }

        // the layer and the departure
        Item {
            width: parent.width
            height: layerRow.implicitHeight
            visible: panel.hasForecast && !panel.collapsed
            Row {
                id: layerRow
                spacing: panel.fs*0.4
                Repeater {
                    model: 4
                    RoundButton {
                        icon: WS.icons[index]
                        checked: panel.shown === index
                        onClicked: weather.shownLayer = index
                    }
                }
            }
            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: panel.fs*0.4
                RoundButton {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "chevron-left"
                    active: weather.departureHours > 0
                    onClicked: weather.departureHours = weather.departureHours - 1
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("DEPARTURE")
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: panel.hasRoute ? WS.clock(panel.s.departureMs) + " "
                                               + (weather.departureHours > 0 ? "+" + weather.departureHours + " " + qsTr("h") : qsTr("now"))
                                             : ""
                        color: "#fff"
                        font: apx.font_narrow(panel.fs, true)
                    }
                }
                RoundButton {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "chevron-right"
                    active: weather.departureHours < weather.departureMax
                    onClicked: weather.departureHours = weather.departureHours + 1
                }
            }
        }

        // what the layer has to say
        Loader {
            width: parent.width
            active: panel.hasForecast && !panel.collapsed
            visible: active
            sourceComponent: [windLayer, cloudLayer, temperatureLayer, precipitationLayer][panel.shown] || null
        }

        // what to mind in it
        Column {
            width: parent.width
            visible: panel.warnings.length > 0
            spacing: 2
            Repeater {
                model: panel.warnings
                Row {
                    spacing: panel.fs*0.3
                    MaterialIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "alert"
                        size: panel.fs
                        color: WS.warn
                    }
                    Text {
                        width: content.width - panel.fs*1.3
                        text: modelData
                        color: WS.warn
                        wrapMode: Text.Wrap
                        font: apx.font_narrow(panel.fs*0.95, true)
                    }
                }
            }
        }
    }
}
