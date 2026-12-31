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

// Precipitation around the route over the map, as a rain radar picture: the stronger the
// denser and from blue to magenta, nothing where it is dry. Over the wet places it falls
// (WeatherFall.qml): rain streaks, snow flakes, a lightning bolt for a thunderstorm.
// A thin frame shows the area the forecast is loaded for. The picture is laid on the map
// at a fixed zoom level, so the map itself moves and scales it
MapQuickItem {
    id: rain

    property var picture: ({}) // Weather.rain
    property var map: ui.map

    readonly property bool has: picture.size > 1
    readonly property int n: has ? picture.size : 1
    // the picture in pixels of the map at this zoom level
    readonly property real level: 10
    readonly property real world: 256 * Math.pow(2, level)
    readonly property real zoom: map ? map.zoomLevel : level
    readonly property real onScreen: Math.pow(2, zoom - level)

    // falling marks: not while the interface animations are switched off
    readonly property bool lively: ui.smooth !== false
    readonly property real markSize: Style.buttonSize*1.1
    readonly property real wet: 0.1 // mm/h, a mark from this on
    // The marks stand on a lattice of the picture, 2...4 mark sizes apart on the screen:
    // the step halves with every zoom level, so they stay in their places on the map
    readonly property real step: markSize*2 * Math.pow(2, -Math.floor(zoom - level))

    visible: has
    coordinate: has ? QtPositioning.coordinate(picture.latitude, picture.longitude) : QtPositioning.coordinate()
    zoomLevel: level
    anchorPoint.x: box.width/2
    anchorPoint.y: box.height/2
    z: 5

    onPictureChanged: {
        canvas.requestPaint()
        marks.clear()
        Qt.callLater(updateMarks) // after the bindings to the picture
    }
    onStepChanged: markTimer.start()
    onVisibleChanged: markTimer.start()

    // Mercator, parts of the world map side
    function worldX(lon) { return (lon + 180) / 360 }
    function worldY(lat)
    {
        var r = lat * Math.PI / 180
        return (1 - Math.log(Math.tan(r) + 1 / Math.cos(r)) / Math.PI) / 2
    }
    // value of the picture at the place, parts of its width and height
    function valueAt(fx, fy)
    {
        var v = picture.values
        var c = Math.max(0, Math.min(n - 1, fx*n - 0.5)), r = Math.max(0, Math.min(n - 1, fy*n - 0.5))
        var c0 = Math.min(n - 2, Math.floor(c)), r0 = Math.min(n - 2, Math.floor(r))
        var kc = c - c0, kr = r - r0
        var a = v[r0*n + c0] || 0, b = v[r0*n + c0 + 1] || 0
        var d = v[(r0 + 1)*n + c0] || 0, e = v[(r0 + 1)*n + c0 + 1] || 0
        return (a + (b - a)*kc)*(1 - kr) + (d + (e - d)*kc)*kr
    }
    function kindAt(fx, fy)
    {
        var c = Math.max(0, Math.min(n - 1, Math.floor(fx*n))), r = Math.max(0, Math.min(n - 1, Math.floor(fy*n)))
        return picture.kinds[r*n + c] || 0
    }

    // the marks of the wet places of the lattice seen on the map; the marks that stay are kept
    function updateMarks()
    {
        if(!has || !visible || !map || !(picture.max >= wet) || map.width <= 0){
            marks.clear()
            return
        }
        // the part of the picture on the screen
        var x0 = 0, x1 = box.width, y0 = 0, y1 = box.height
        var middle = worldX(picture.longitude)
        var top = worldY(picture.latitude) - picture.height/2
        var corners = [Qt.point(0, 0), Qt.point(map.width, 0), Qt.point(0, map.height), Qt.point(map.width, map.height)]
        var sx0 = 1e18, sx1 = -1e18, sy0 = 1e18, sy1 = -1e18, seen = true
        for(var k = 0; k < 4; ++k){
            var c = map.toCoordinate(corners[k], false)
            if(!c.isValid){
                seen = false
                break
            }
            // from the middle of the picture the short way round: it may lie across
            // the antimeridian, where the longitudes of the map start anew
            var dx = worldX(c.longitude) - middle
            dx -= Math.round(dx)
            var x = (dx + picture.width/2) * world, y = (worldY(c.latitude) - top) * world
            sx0 = Math.min(sx0, x); sx1 = Math.max(sx1, x)
            sy0 = Math.min(sy0, y); sy1 = Math.max(sy1, y)
        }
        if(seen){
            x0 = Math.max(x0, sx0); x1 = Math.min(x1, sx1)
            y0 = Math.max(y0, sy0); y1 = Math.min(y1, sy1)
        }
        var st = step
        while(((x1 - x0)/st + 1) * ((y1 - y0)/st + 1) > 400)
            st *= 2

        var want = {}
        // in the middle of the lattice cells: no mark on the frame
        for(var j = Math.floor(y0/st); (j + 0.5)*st <= y1; ++j){
            var shift = (j & 1) ? st*0.75 : st*0.25 // every other row is shifted
            for(var i = Math.floor(x0/st) - 1; i*st + shift <= x1; ++i){
                var mx = i*st + shift, my = (j + 0.5)*st
                if(mx < x0 || my < y0)
                    continue
                var v = valueAt(mx/box.width, my/box.height)
                if(v >= wet)
                    want[st + ":" + i + ":" + j] = {"mx": mx, "my": my, "rate": v,
                                                    "kind": kindAt(mx/box.width, my/box.height)}
            }
        }
        for(var m = marks.count - 1; m >= 0; --m){
            var key = marks.get(m).key
            if(want[key])
                delete want[key]
            else
                marks.remove(m)
        }
        for(var w in want){
            var p = want[w]
            marks.append({"key": w, "mx": p.mx, "my": p.my, "rate": p.rate, "kind": p.kind})
        }
    }

    ListModel { id: marks }
    // the map moves: a few times a second is enough
    Timer {
        id: markTimer
        interval: 250
        onTriggered: rain.updateMarks()
    }
    Connections {
        target: rain.map
        enabled: rain.visible
        function onCenterChanged() { markTimer.start() }
        function onBearingChanged() { markTimer.start() }
        function onWidthChanged() { markTimer.start() }
        function onHeightChanged() { markTimer.start() }
    }

    sourceItem: Item {
        id: box
        width: rain.has ? rain.picture.width * rain.world : 1
        height: rain.has ? rain.picture.height * rain.world : 1

        // one small cell per value, stretched smooth over the area
        Canvas {
            id: canvas
            width: rain.n
            height: rain.n
            smooth: true
            opacity: 0.85
            transform: Scale {
                xScale: box.width / canvas.width
                yScale: box.height / canvas.height
            }
            onWidthChanged: requestPaint()
            onPaint: {
                var ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                if(!rain.has)
                    return
                var v = rain.picture.values, n = rain.n
                for(var r = 0; r < n; ++r){
                    for(var c = 0; c < n; ++c){
                        var color = WS.rainColor(v[r*n + c])
                        if(!color)
                            continue
                        ctx.fillStyle = color
                        ctx.fillRect(c, r, 1, 1)
                    }
                }
            }
        }
        // The frame, the same on the screen at any zoom. Four plain bars: a Rectangle border
        // a fraction of a pixel wide is drawn wrong when the map scales it up
        Repeater {
            model: 4
            Rectangle {
                readonly property real line: 1.5 / rain.onScreen
                readonly property bool upright: index >= 2
                x: index === 3 ? box.width - line : 0
                y: index === 1 ? box.height - line : 0
                width: upright ? line : box.width
                height: upright ? box.height : line
                color: "#70ffffff"
            }
        }
        // the marks keep their size on the screen and fall down the screen
        Repeater {
            model: marks
            Item {
                x: model.mx
                y: model.my
                scale: 1 / rain.onScreen
                rotation: rain.map ? rain.map.bearing : 0
                WeatherFall {
                    anchors.centerIn: parent
                    rate: model.rate
                    kind: model.kind
                    size: rain.markSize
                    running: rain.lively
                }
            }
        }
    }
}
