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

import Apx.Elevation 1.0

import "WeatherStyle.js" as WS

// The terrain under the route on the charts of the weather (WeatherSection.qml), taken from
// the elevation map: the items that draw the chart of that plugin, with its profiles of
// the paths to the waypoints, so both charts show the same ground. The path to the first
// waypoint (the takeoff) has no profile there, and a profile may be not ready yet: there
// elevationAt() is NaN and the chart draws the ground of the forecast model.
// The file is loaded only while the elevation map works: its module is not there otherwise
Item {
    id: terrain

    // Null until given. Not left undefined: a Connections with such a target takes its
    // parent for the target, and tells that it has no such signal
    property var chart: null        // WeatherSection
    property var mission: null      // of the unit
    property var elevationmap: null // the plugin
    property var weather: null      // the weather plugin, told the lowest terrain

    // a profile came or went
    signal changed()

    readonly property bool has: chart ? chart.has : false
    readonly property var waypoints: (has && chart.section.waypoints) ? chart.section.waypoints : []

    // the plot of the chart is a picture of cols x rows cells centred on its values
    readonly property real viewSpan: has ? chart.dist * chart.cols / (chart.cols - 1) : 1
    readonly property real viewStart: has ? -0.5 * chart.dist / (chart.cols - 1) : 0
    readonly property real altSpan: has ? chart.altMax - chart.altMin : 1
    readonly property real minHeight: has ? chart.altMin - 0.5 * altSpan / (chart.rows - 1) : 0
    readonly property real maxHeight: has ? minHeight + altSpan * chart.rows / (chart.rows - 1) : 1

    // The chart goes down to the lowest terrain: the plugin is told it, and makes the chart
    // anew when it is another. A moment later: the profiles come one after another
    onChanged: lowest.restart()
    onViewSpanChanged: lowest.restart()
    Connections {
        target: terrain.chart
        function onSectionChanged() { lowest.restart() }
    }
    Timer {
        id: lowest
        interval: 200
        onTriggered: {
            if(!terrain.weather || !terrain.has)
                return
            var min = NaN
            for(var c = 0; c < terrain.chart.cols; ++c){
                var v = terrain.elevationAt(terrain.chart.distOf(c))
                if(!isNaN(v) && !(v >= min))
                    min = v
            }
            terrain.weather.terrainMin = min
        }
    }
    Component.onDestruction: if(weather) weather.terrainMin = NaN

    // height of the terrain at the distance of the route [m MSL], NaN when it is not known
    function elevationAt(d)
    {
        for(var i = 0; i < segments.count; ++i){
            var s = segments.itemAt(i)
            if(!s || !s.visible)
                continue
            var v = s.elevationAt(d)
            if(!isNaN(v))
                return v
        }
        return NaN
    }

    Repeater {
        id: segments
        model: terrain.mission ? terrain.mission.wp.mapModel : null
        onCountChanged: terrain.changed()
        delegate: TerrainProfileItem {
            id: segment

            required property var modelData
            readonly property int num: modelData ? modelData.num : -1
            // the path to the waypoint: between two of the waypoints of the route
            readonly property bool known: num > 0 && num < terrain.waypoints.length
            readonly property real start: known ? terrain.waypoints[num - 1] : 0
            readonly property real length: known ? terrain.waypoints[num] - start : 0

            anchors.fill: parent
            clip: true
            visible: known && length > 0

            missionItem: modelData
            xOffset: start
            segmentLength: length
            viewStart: terrain.viewStart
            viewSpan: terrain.viewSpan
            minHeight: terrain.minHeight
            maxHeight: terrain.maxHeight
            fillColor: WS.ground
            lineColor: WS.groundLine
            lineWidth: 1

            onPointCountChanged: terrain.changed()
            onVisibleChanged: terrain.changed()
            onStartChanged: terrain.changed()
            onLengthChanged: terrain.changed()

            // The plugin is not given to the item: it would draw the lowest terrain of the
            // corridor too. So the item is told here when the plugin attaches its data to
            // the waypoint later than the item was made
            Connections {
                target: terrain.elevationmap
                function onTerrainsChanged()
                {
                    segment.missionItem = null
                    segment.missionItem = segment.modelData
                }
            }
        }
    }
}
