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

// A number shown as a tile: title, value, change over the time window and a history chart.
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

    // the chart history is kept by NumbersModel when the items are recreated:
    // the same key means the same data
    property string historyKey
    function saveHistory()
    {
        return contentItem && contentItem.saveHistory ? contentItem.saveHistory() : undefined
    }
    function restoreHistory(h)
    {
        if(h && contentItem && contentItem.restoreHistory)
            contentItem.restoreHistory(h)
    }

    // digits after the decimal point of the displayed value
    readonly property int valuePrecision: {
        var m=/\.(\d+)/.exec(value)
        return m?Math.min(6, m[1].length):0
    }

    // the background is colored: the chart goes white
    readonly property bool attention: active || warning || error
    property color chartColor: attention?"#fff":"#5b9bf8"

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
        radius: control.height*0.06
        border.width: 1
        border.color: (control.enabled && control.hovered)?"#60ffffff":"#20ffffff"
    }

    contentComponent: Component {
        Item {
            id: content
            readonly property real margin: control.height*0.07
            readonly property real smallSize: control.height*0.2

            // change of the value over the collected history
            readonly property string deltaText: {
                var d=spark.delta
                if(!isFinite(d)) return ""
                var s=Math.abs(d).toFixed(control.valuePrecision)
                if(Number(s)===0) return ""
                return (d>0?"+":"-")+s
            }
            readonly property int deltaSign: deltaText===""?0:(spark.delta>0?1:-1)

            function saveHistory() { return spark.history() }
            function restoreHistory(h) { spark.setHistory(h) }

            Text {
                id: titleText
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.right: deltaRow.left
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
                id: deltaRow
                anchors.right: parent.right
                anchors.rightMargin: content.margin
                anchors.verticalCenter: titleText.verticalCenter
                spacing: content.margin*0.4
                visible: spark.count>0
                MaterialIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    size: content.smallSize
                    color: control.textColor
                    name: content.deltaSign>0
                          ? "trending-up"
                          : content.deltaSign<0
                            ? "trending-down"
                            : "trending-neutral"
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: text!==""
                    text: content.deltaText
                    font: apx.font_narrow(content.smallSize)
                    color: control.textColor
                    textFormat: Text.PlainText
                }
            }

            Text {
                id: valueText
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: titleText.bottom
                anchors.leftMargin: content.margin
                anchors.rightMargin: content.margin
                anchors.topMargin: -content.margin*0.5
                text: control.value.toUpperCase()
                font: apx.font_narrow(control.height*0.36)
                color: control.valueColor
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }

            Sparkline {
                id: spark
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.top: valueText.baseline
                anchors.leftMargin: 1
                anchors.rightMargin: 1
                anchors.bottomMargin: 1
                anchors.topMargin: content.margin*0.5

                value: Number(control.chartValue)
                window: control.trendWindow
                resolution: 120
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
