/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2020, Aliaksei Stratsilatau <sa@uavos.com>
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

import APX.Charts

// A number shown as a tile: title, value, rate of change and a history chart.
// Created by NumbersModel instead of NumbersItem, so alerts, actions and averaging are the same.
NumbersItem {
    id: control

    // numeric value for the chart, bound by NumbersModel
    property var chartValue
    // chart time window [s], "trend" of the number config (empty: default)
    property var trend: 0
    readonly property real trendWindow: {
        var t=parseFloat(trend)
        return t>0?t:60
    }

    // the rate of change is measured over this time [s], "ratet" of the number config
    // (empty: the time window of the chart)
    property var ratet: 0
    readonly property real rateWindow: {
        var t=parseFloat(ratet)
        return t>0?t:trendWindow
    }

    // "rate" of the number config: an expression shown by the arrow instead of the
    // measured rate of change, i.e. vertical speed for altitude. Bound by NumbersModel.
    property bool rateCustom: false
    property var rateValue
    property string rateUnits // known when the expression is a single fact

    // a third of the normal tile height: all sizes of the contents are based on it
    property real unitSize: height/3

    // units of the value, known for numbers bound to a single fact.
    // Shown small after the value; long units of derived values do not fit.
    readonly property string units: (fact && fact.units)?fact.units:""
    readonly property bool unitsShown: units!=="" && units.length<=5
    // the text of a fact (a number without precision) ends with the same units: show them once
    readonly property string valueShown: {
        var s=String(value)
        if(unitsShown && s.toLowerCase().endsWith(units.toLowerCase()))
            s=s.slice(0, s.length-units.length).trim()
        return s.toUpperCase()
    }

    // "nautical" of the number config: the second line shows the value in nautical units
    property var nautical: false
    readonly property bool nauticalOn: nautical===true || nautical==="true"
    // the second line exists in all tiles of the panel, so the charts have the same height
    property bool nauticalRow: false
    // Digits follow the precision of the value, shifted by the size of the unit to keep
    // the same resolution: a foot per minute is 200 times finer than a meter per second,
    // a nautical mile is 1852 times coarser than a meter.
    readonly property string nauticalText: {
        if(!nauticalOn || !fact) return ""
        var v=Number(chartValue)
        if(!isFinite(v)) return ""
        var n=fact.name
        var p=valuePrecision
        switch(units){
        case "m/s":
            if(n==="vspeed" || n==="vse")
                return (v*196.850394).toFixed(Math.max(0, p-2))+" ft/min"
            return (v*1.943844).toFixed(p)+" kts"
        case "m":
            if(["altitude","hmsl","agl","laser","radio","sonic","adj"].indexOf(n)>=0)
                return (v*3.28084).toFixed(p)+" ft"
            return (v/1852).toFixed(Math.min(6, p+3))+" nm"
        case "km":
            return (v*0.539957).toFixed(p)+" nm"
        }
        return ""
    }

    // the chart history is kept by NumbersModel when the items are recreated:
    // the same key means the same data
    property string historyKey
    function saveHistory()
    {
        return {
            "chart": (contentItem && contentItem.saveHistory)?contentItem.saveHistory():undefined,
            "avg": avgEnabled?avgState():undefined
        }
    }
    function restoreHistory(h)
    {
        if(!h) return
        // the moving average first: the chart continues from the averaged value,
        // not from the raw one the new item has started with
        if(h.avg && avgEnabled)
            avgRestore(h.avg)
        if(h.chart && contentItem && contentItem.restoreHistory)
            contentItem.restoreHistory(h.chart)
    }

    // digits after the decimal point of the displayed value
    readonly property int valuePrecision: {
        var m=/\.(\d+)/.exec(value)
        return m?Math.min(6, m[1].length):0
    }

    // the background is colored: the chart goes white
    readonly property bool attention: active || warning || error
    property color chartColor: attention?"#fff":"#5b9bf8"
    // rate of change: the arrow shows the direction, rising is green, falling and steady are gray.
    // Red and orange are left for alarms and warnings.
    property color risingColor: attention?textColor:"#7fd17f"

    normalColor: "#d9141a20"

    padding: 0
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0
    topInset: 0
    bottomInset: 0

    background: Rectangle {
        color: control.color
        radius: control.unitSize*0.18
        border.width: 1
        border.color: (control.enabled && control.hovered)?"#60ffffff":"#20ffffff"
    }

    contentComponent: Component {
        Item {
            id: content
            readonly property real margin: control.unitSize*0.21
            readonly property real smallSize: control.unitSize*0.6

            // the configured expression or the measured change of the value per second
            readonly property real rate: control.rateCustom?Number(control.rateValue):spark.rate
            // one digit more than the value shows; no sign: the direction is the arrow
            readonly property string rateText: {
                if(!isFinite(rate)) return ""
                var s=Math.abs(rate).toFixed(control.valuePrecision+1)
                if(Number(s)===0) return ""
                if(!control.rateCustom) return s+"/s"
                var u=control.rateUnits
                return (u!=="" && u.length<=5)?s+" "+u:s
            }
            readonly property int rateSign: rateText===""?0:(rate>0?1:-1)
            readonly property color rateColor: rateSign>0?control.risingColor:control.textColor

            function saveHistory() { return spark.history() }
            function restoreHistory(h) { spark.setHistory(h) }

            Text {
                id: titleText
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.right: rateRow.left
                anchors.leftMargin: content.margin
                anchors.topMargin: content.margin*0.6
                anchors.rightMargin: content.margin
                text: control.text
                font: apx.font_narrow(content.smallSize)
                color: control.textColor
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }

            Row {
                id: rateRow
                anchors.right: parent.right
                anchors.rightMargin: content.margin
                anchors.verticalCenter: titleText.verticalCenter
                spacing: content.margin*0.4
                visible: isFinite(content.rate)
                MaterialIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    size: content.smallSize
                    color: content.rateColor
                    name: content.rateSign>0
                          ? "trending-up"
                          : content.rateSign<0
                            ? "trending-down"
                            : "trending-neutral"
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: text!==""
                    text: content.rateText
                    font: apx.font_narrow(content.smallSize)
                    color: content.rateColor
                    textFormat: Text.PlainText
                }
            }

            Text {
                id: valueText
                anchors.left: parent.left
                anchors.top: titleText.bottom
                anchors.leftMargin: content.margin
                anchors.topMargin: -content.margin*0.5
                width: Math.min(implicitWidth, parent.width-content.margin*2-unitsText.width)
                text: control.valueShown
                font: apx.font_narrow(control.unitSize*1.08)
                color: control.valueColor
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
            Text {
                id: unitsText
                anchors.left: valueText.right
                anchors.baseline: valueText.baseline
                leftPadding: content.margin*0.3
                visible: control.unitsShown
                width: visible?implicitWidth:0
                text: control.units
                font: apx.font_narrow(content.smallSize)
                color: control.textColor
                textFormat: Text.PlainText
            }
            Text {
                id: nauticalText
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: valueText.baseline
                anchors.leftMargin: content.margin
                anchors.rightMargin: content.margin
                anchors.topMargin: content.margin*0.3
                visible: control.nauticalRow
                text: control.nauticalText
                font: apx.font_narrow(content.smallSize*0.95)
                color: control.valueColor
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }

            Sparkline {
                id: spark
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.top: control.nauticalRow?nauticalText.bottom:valueText.baseline
                anchors.leftMargin: 1
                anchors.rightMargin: 1
                anchors.bottomMargin: 1
                anchors.topMargin: control.nauticalRow?0:content.margin*0.5

                value: Number(control.chartValue)
                window: control.trendWindow
                resolution: 120
                rateWindow: control.rateWindow
                // sensor noise around the last displayed digit stays flat
                minimumSpan: Math.pow(10, 1-control.valuePrecision)
                color: control.chartColor
                lineWidth: ui.antialiasing?1.5:1.2
            }

            // history belongs to the unit
            Connections {
                target: apx.fleet
                function onCurrentChanged() { spark.clear() }
            }
        }
    }
}
