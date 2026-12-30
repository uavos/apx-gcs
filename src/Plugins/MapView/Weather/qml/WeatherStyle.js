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
.pragma library

// Colours and number formats of the weather layers, shared by the map items and the panel

// layers, the order of the Weather::Layer enum
var Wind = 0
var Clouds = 1
var Temperature = 2
var Precipitation = 3

var good = "#4CD964"
var note = "#FFD60A"
var warn = "#FF9F0A"
var bad = "#FF453A"
var ice = "#FF4FD8"
var none = "#8E9AA6" // no forecast

var sky = "#17324F"    // clear air on the cloud chart
var cloud = "#EEF3F8"  // overcast
var ground = "#4A4038" // under the terrain on the charts
var groundLine = "#8A7A66" // the line of the terrain of the elevation map

// colour scales: [value, "#rrggbb"], ascending
var scales = [
    [[0, "#6EC6FF"], [5, "#4CD964"], [10, "#FFD60A"], [15, "#FF9F0A"], [20, "#FF453A"]],      // wind, m/s
    [[0, sky], [50, "#8497AB"], [100, cloud]],                                               // cloud cover, %
    [[-20, "#7B61FF"], [-10, "#4C8DFF"], [0, "#6EC6FF"], [10, "#4CD964"], [20, "#FFD60A"], [30, "#FF453A"]], // deg C
    [[0.1, "#6EC6FF"], [1, "#4C8DFF"], [4, "#7B61FF"], [10, "#FF4FD8"]]                       // precipitation, mm/h
]
var units = ["m/s", "%", "°C", "mm/h"]
var icons = ["weather-windy", "weather-cloudy", "thermometer", "weather-pouring"]

function channel(hex, i)
{
    return parseInt(hex.substr(1 + i*2, 2), 16) / 255
}
// [r, g, b] of the value on the scale of the layer, null with no value
function scaleRgb(layer, v)
{
    var s = scales[layer]
    if(v === undefined || v === null || isNaN(v) || !s)
        return null
    var a = s[0][1], b = a, k = 0
    if(v >= s[s.length-1][0]){
        a = b = s[s.length-1][1]
    }else if(v > s[0][0]){
        for(var i = 1; i < s.length; ++i){
            if(v > s[i][0])
                continue
            a = s[i-1][1]
            b = s[i][1]
            k = (v - s[i-1][0]) / (s[i][0] - s[i-1][0])
            break
        }
    }
    return [channel(a,0) + (channel(b,0) - channel(a,0))*k,
            channel(a,1) + (channel(b,1) - channel(a,1))*k,
            channel(a,2) + (channel(b,2) - channel(a,2))*k]
}
function scaleColor(layer, v)
{
    var c = scaleRgb(layer, v)
    return c ? Qt.rgba(c[0], c[1], c[2], 1) : none
}
// precipitation over the map: nothing under a trace, the stronger the denser
function rainColor(v)
{
    if(v === undefined || v === null || isNaN(v) || v < 0.03)
        return null
    var c = scaleRgb(Precipitation, v)
    var a = v < 0.1 ? (v - 0.03) / 0.07 * 0.4 : Math.min(0.8, 0.4 + Math.log(v / 0.1) / Math.log(100) * 0.4)
    return Qt.rgba(c[0], c[1], c[2], a)
}

// numbers
function has(v)
{
    return v !== undefined && v !== null && !isNaN(v)
}
function num(v, d)
{
    return has(v) ? v.toFixed(d === undefined ? 0 : d) : "---"
}
function signed(v, d)
{
    return has(v) ? (v > 0 ? "+" : "") + v.toFixed(d === undefined ? 0 : d) : "---"
}
function deg(v)
{
    if(!has(v)) return "---"
    var a = Math.round(v) % 360
    if(a < 0) a += 360
    return ("00" + a).slice(-3) + "°"
}
function km(m, d)
{
    return has(m) ? (m / 1000).toFixed(d === undefined ? 1 : d) : "---"
}
// seconds as h:mm:ss
function duration(s)
{
    if(!has(s)) return "---"
    s = Math.round(s)
    return Math.floor(s / 3600) + ":" + ("0" + Math.floor(s / 60) % 60).slice(-2) + ":" + ("0" + (s % 60)).slice(-2)
}
function clock(ms)
{
    if(!has(ms) || ms <= 0) return "--:--"
    var d = new Date(ms)
    return ("0" + d.getHours()).slice(-2) + ":" + ("0" + d.getMinutes()).slice(-2)
}
