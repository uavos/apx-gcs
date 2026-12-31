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

// The air along the route by the altitudes: the cloud cover or the temperature in colour,
// the distance across and the altitude up, as the terrain elevation chart. Over it: the
// terrain, the planned altitude line, the cloud base or the 0 °C level, the waypoints and
// the aircraft when it is by the route. The values under the mouse are in the readout.
// The terrain is the one of the elevation map while that plugin works (WeatherTerrain.qml):
// the same ground as on its chart. Where it has none, and without it, the ground is the one
// of the forecast model: a height in every forecast place, kilometres apart, so only a hint
Item {
    id: chart

    property var section: ({})   // Weather.section
    property int mode: WS.Clouds // WS.Clouds or WS.Temperature
    property real fs: Style.fontSize*0.9

    // the mission of the unit, for the terrain of the elevation map, and the weather plugin
    property var mission: null
    property var weather: null
    readonly property var elevationmap: (apx.tools && apx.tools.elevationmap) ? apx.tools.elevationmap : null
    readonly property var terrain: terrainLoader.item

    // height of the ground under the column [m MSL]
    function groundAt(c)
    {
        if(terrain){
            var v = terrain.elevationAt(distOf(c))
            if(!isNaN(v))
                return v
        }
        return section.ground[c]
    }

    // the aircraft, zeros when there is no position
    property real planeLat: 0
    property real planeLon: 0
    property real planeAlt: 0 // m MSL

    // the values under the mouse, or at the aircraft
    readonly property string readout: at(hoverCol >= 0 ? hoverCol : planeCol,
                                         hoverCol >= 0 ? hoverAlt : planeAlt,
                                         hoverCol < 0)
    // place of the route under the mouse, for a mark on the map
    readonly property bool pointing: hoverCol >= 0
    readonly property real pointedLat: (pointing && has) ? section.latitude[hoverCol] : 0
    readonly property real pointedLon: (pointing && has) ? section.longitude[hoverCol] : 0

    readonly property bool has: section.cols > 1 && section.rows > 1
    readonly property int cols: has ? section.cols : 0
    readonly property int rows: has ? section.rows : 0
    readonly property real dist: has ? section.distance : 1
    readonly property real altMin: has ? section.altMin : 0
    readonly property real altMax: has ? section.altMax : 1
    readonly property var values: has ? (mode === WS.Temperature ? section.temp : section.cloud) : []

    readonly property color dim: "#9AA7B4"
    readonly property real axisW: fs*2.7
    readonly property real axisH: fs*1.3
    readonly property real topH: fs*1.2

    property int hoverCol: -1
    property real hoverAlt: 0

    // the cells of the picture are centred on the values: the first column is the route
    // start, the last is its end, the lower row is altMin
    function xOf(d) { return (d / dist * (cols - 1) + 0.5) / cols * plot.width }
    function yOf(h) { return (1 - ((h - altMin) / (altMax - altMin) * (rows - 1) + 0.5) / rows) * plot.height }
    function distOf(c) { return dist * c / (cols - 1) }

    // value of the column at the altitude, between the rows
    function valueAt(c, h)
    {
        var fr = (h - altMin) / (altMax - altMin) * (rows - 1)
        if(fr < 0 || fr > rows - 1)
            return NaN
        var r0 = Math.min(rows - 2, Math.floor(fr))
        var a = values[r0*cols + c], b = values[(r0 + 1)*cols + c]
        if(isNaN(a)) return b
        if(isNaN(b)) return a
        return a + (b - a)*(fr - r0)
    }
    function valueText(v)
    {
        if(!WS.has(v))
            return "---"
        return mode === WS.Temperature ? WS.signed(v, 1) + " °C" : WS.num(v) + " %"
    }
    function at(c, h, plane)
    {
        if(!has || c < 0 || c >= cols)
            return ""
        var alt = section.alt[c]
        var text = (plane ? qsTr("Aircraft") + "  " : "") + WS.km(distOf(c)) + " km"
        text += "   " + WS.num(h) + " m: " + (h < groundAt(c) ? qsTr("ground") : valueText(valueAt(c, h)))
        text += "   " + qsTr("route") + " " + WS.num(alt) + " m: " + valueText(valueAt(c, alt))
        if(mode === WS.Temperature){
            if(WS.has(section.freezing[c]))
                text += "   0 °C: " + WS.num(Math.round(section.freezing[c]/10)*10) + " m"
        }else{
            text += "   " + qsTr("base") + ": "
                    + (WS.has(section.base[c]) ? "~" + WS.num(Math.round(section.base[c]/10)*10) + " m" : qsTr("none"))
        }
        return text
    }

    // the column the aircraft is by, -1 when it is away from the route
    readonly property int planeCol: {
        if(!has || (planeLat === 0 && planeLon === 0))
            return -1
        var lat = section.latitude, lon = section.longitude
        var k = Math.cos(planeLat * Math.PI / 180)
        var best = -1, bestD = 1e18
        for(var c = 0; c < cols; ++c){
            var dy = (lat[c] - planeLat) * 111320
            var dx = (lon[c] - planeLon) * 111320 * k
            var d = dx*dx + dy*dy
            if(d < bestD){
                bestD = d
                best = c
            }
        }
        var near = Math.max(1500, dist / (cols - 1) * 1.5)
        return bestD <= near*near ? best : -1
    }

    // round values of the axis from the lower to the upper, at most the count of them
    function ticks(from, to, steps, count)
    {
        var step = steps[steps.length - 1]
        for(var i = 0; i < steps.length; ++i){
            if((to - from) / steps[i] <= count){
                step = steps[i]
                break
            }
        }
        var list = []
        for(var v = Math.ceil(from / step) * step; v <= to + step*0.001; v += step)
            list.push(v)
        return list
    }
    readonly property var altTicks: has ? ticks(altMin, altMax, [100, 200, 250, 500, 1000, 2000, 5000], 6) : []
    readonly property var distTicks: has ? ticks(0, dist, [500, 1000, 2000, 5000, 10000, 20000, 50000, 100000,
                                                         200000, 500000, 1000000], 7) : []

    // waypoint numbers that do not run into each other
    readonly property var wpLabels: {
        var list = []
        if(!has || plot.width <= 0)
            return list
        var wp = section.waypoints
        var last = -1e9
        for(var i = 0; i < wp.length; ++i){
            var x = xOf(wp[i])
            if(x - last < fs*1.3)
                continue
            last = x
            list.push({"x": x, "text": String(i + 1)})
        }
        return list
    }

    onValuesChanged: { raster.requestPaint(); soil.requestPaint(); lines.requestPaint() }

    // altitude axis
    Repeater {
        model: chart.altTicks
        Text {
            x: 0
            y: plot.y + chart.yOf(modelData) - height/2
            width: chart.axisW - chart.fs*0.3
            horizontalAlignment: Text.AlignRight
            text: modelData
            color: chart.dim
            font: apx.font_narrow(chart.fs*0.75)
        }
    }
    Text {
        x: 0
        y: 0
        width: chart.axisW - chart.fs*0.3
        horizontalAlignment: Text.AlignRight
        visible: chart.has
        text: qsTr("m")
        color: chart.dim
        font: apx.font_narrow(chart.fs*0.75)
    }
    // distance axis
    Repeater {
        model: chart.distTicks
        Text {
            x: Math.min(plot.x + chart.xOf(modelData) - (index === 0 ? 0 : width/2), chart.width - width)
            y: plot.y + plot.height + 1
            text: (modelData / 1000) + (index === chart.distTicks.length - 1 ? " km" : "")
            color: chart.dim
            font: apx.font_narrow(chart.fs*0.75)
        }
    }
    // waypoints
    Repeater {
        model: chart.wpLabels
        Text {
            x: plot.x + modelData.x - width/2
            y: 0
            text: modelData.text
            color: "#fff"
            font: apx.font_narrow(chart.fs*0.75, true)
        }
    }

    Rectangle {
        id: plot
        x: chart.axisW
        y: chart.topH
        width: chart.width - chart.axisW - 1
        height: chart.height - chart.topH - chart.axisH
        color: "#000"
        clip: true

        // one small cell per value, stretched smooth over the plot
        Canvas {
            id: raster
            width: Math.max(1, chart.cols)
            height: Math.max(1, chart.rows)
            smooth: true
            transform: Scale {
                xScale: plot.width / raster.width
                yScale: plot.height / raster.height
            }
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                var ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                if(!chart.has)
                    return
                var v = chart.values, cols = chart.cols, rows = chart.rows, mode = chart.mode
                for(var r = 0; r < rows; ++r){
                    for(var c = 0; c < cols; ++c){
                        var x = v[r*cols + c]
                        ctx.fillStyle = isNaN(x) ? WS.ground : WS.scaleColor(mode, x)
                        ctx.fillRect(c, rows - 1 - r, 1, 1)
                    }
                }
            }
        }

        // the ground of the forecast model, where the elevation map has none
        Canvas {
            id: soil
            anchors.fill: parent
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                var ctx = getContext("2d")
                ctx.reset()
                if(!chart.has)
                    return
                var s = chart.section, cols = chart.cols, t = chart.terrain
                // the columns the elevation map has no ground for, in runs
                var c = 0
                ctx.fillStyle = WS.ground
                while(c < cols){
                    if(t && !isNaN(t.elevationAt(chart.distOf(c)))){
                        ++c
                        continue
                    }
                    var first = c
                    while(c < cols && !(t && !isNaN(t.elevationAt(chart.distOf(c)))))
                        ++c
                    var last = c - 1
                    // a run goes half a column out to its sides: to the edges of the plot,
                    // or to where the ground of the elevation map goes on
                    var x0 = first === 0 ? 0 : (chart.xOf(chart.distOf(first - 1)) + chart.xOf(chart.distOf(first))) / 2
                    var x1 = last === cols - 1 ? width : (chart.xOf(chart.distOf(last)) + chart.xOf(chart.distOf(last + 1))) / 2
                    ctx.beginPath()
                    ctx.moveTo(x0, height)
                    ctx.lineTo(x0, chart.yOf(s.ground[first]))
                    for(var i = first; i <= last; ++i)
                        ctx.lineTo(chart.xOf(chart.distOf(i)), chart.yOf(s.ground[i]))
                    ctx.lineTo(x1, chart.yOf(s.ground[last]))
                    ctx.lineTo(x1, height)
                    ctx.closePath()
                    ctx.fill()
                }
            }
        }

        // the terrain of the elevation map, see WeatherTerrain.qml
        Loader {
            id: terrainLoader
            anchors.fill: parent
            active: chart.has && chart.mission && chart.elevationmap && chart.elevationmap.active === true
            source: active ? Qt.resolvedUrl("WeatherTerrain.qml") : ""
            onLoaded: {
                item.chart = chart
                item.weather = Qt.binding(function(){ return chart.weather })
                item.elevationmap = Qt.binding(function(){ return chart.elevationmap })
                // the last: the items of the terrain are made with it
                item.mission = Qt.binding(function(){ return chart.mission })
                soil.requestPaint()
            }
            onItemChanged: soil.requestPaint()
        }
        Connections {
            target: chart.terrain
            function onChanged() { soil.requestPaint() }
        }

        Canvas {
            id: lines
            anchors.fill: parent
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()

            // line through the values of the columns, broken where there is none
            function trace(ctx, v)
            {
                var open = false
                ctx.beginPath()
                for(var c = 0; c < chart.cols; ++c){
                    if(!WS.has(v[c])){
                        open = false
                        continue
                    }
                    var x = chart.xOf(chart.distOf(c)), y = chart.yOf(v[c])
                    if(open)
                        ctx.lineTo(x, y)
                    else
                        ctx.moveTo(x, y)
                    open = true
                }
                ctx.stroke()
            }
            onPaint: {
                var ctx = getContext("2d")
                ctx.reset()
                if(!chart.has)
                    return
                var s = chart.section

                // the waypoints
                ctx.strokeStyle = "rgba(255,255,255,0.25)"
                ctx.lineWidth = 1
                var wp = s.waypoints
                for(var i = 0; i < wp.length; ++i){
                    var x = Math.round(chart.xOf(wp[i])) + 0.5
                    ctx.beginPath()
                    ctx.moveTo(x, 0)
                    ctx.lineTo(x, height)
                    ctx.stroke()
                }

                // the cloud base or the 0 °C level
                ctx.lineWidth = 1.5
                ctx.setLineDash([4, 3])
                if(chart.mode === WS.Temperature){
                    ctx.strokeStyle = "#101820"
                    trace(ctx, s.freezing)
                }else{
                    ctx.strokeStyle = WS.warn
                    trace(ctx, s.base)
                }
                ctx.setLineDash([])

                // the planned altitude
                ctx.lineJoin = "round"
                ctx.strokeStyle = "rgba(0,0,0,0.75)"
                ctx.lineWidth = 5
                trace(ctx, s.alt)
                ctx.strokeStyle = "#fff"
                ctx.lineWidth = 2
                trace(ctx, s.alt)
            }
        }

        // the aircraft
        MaterialIcon {
            visible: chart.planeCol >= 0
            x: (visible ? chart.xOf(chart.distOf(chart.planeCol)) : 0) - width/2
            y: Math.max(0, Math.min(plot.height, visible ? chart.yOf(chart.planeAlt) : 0)) - height/2
            name: "airplane"
            size: chart.fs*1.5
            color: "#fff"
            style: Text.Outline
            styleColor: "#000"
            rotation: 90
        }

        // under the mouse
        Rectangle {
            visible: chart.hoverCol >= 0
            x: (visible ? chart.xOf(chart.distOf(chart.hoverCol)) : 0) - width/2
            width: 3
            height: plot.height
            color: "#80000000"
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 1
                height: parent.height
                color: "#fff"
            }
        }
        Rectangle {
            visible: chart.hoverCol >= 0
            x: (visible ? chart.xOf(chart.distOf(chart.hoverCol)) : 0) - width/2
            y: (visible ? chart.yOf(chart.hoverAlt) : 0) - height/2
            width: chart.fs*0.9
            height: width
            radius: width/2
            color: "#fff"
            border.color: "#000"
            border.width: 2
        }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.NoButton
            function point(mouse)
            {
                if(!chart.has)
                    return
                var c = Math.round((mouse.x / plot.width * chart.cols - 0.5))
                chart.hoverCol = Math.max(0, Math.min(chart.cols - 1, c))
                var fr = (1 - mouse.y / plot.height) * chart.rows - 0.5
                fr = Math.max(0, Math.min(chart.rows - 1, fr))
                chart.hoverAlt = chart.altMin + (chart.altMax - chart.altMin) * fr / (chart.rows - 1)
            }
            onPositionChanged: (mouse) => point(mouse)
            onEntered: point({"x": mouseX, "y": mouseY})
            onExited: chart.hoverCol = -1
        }
    }
    onHasChanged: if(!has) hoverCol = -1
}
