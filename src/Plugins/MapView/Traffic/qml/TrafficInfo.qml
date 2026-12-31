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

// What is told of an ADS-B aircraft next to its mark, on the flat map (TrafficItem.qml) and
// on the 3D map (TrafficMap3DItems.qml): callsign and ICAO hex, category and type, the baro
// altitude with the vertical speed, the altitude above the unit with the time to the
// conflict, the speed, the distance and the bearing
Rectangle {
    id: info

    property var aircraft          // the row of the aircraft model
    property var traffic: apx.tools.traffic
    property color levelColor: "#00FFFF"
    property bool pinned: false
    property real fs: Style.fontSize*0.8

    readonly property bool nm: traffic.nautical

    width: infoColumn.implicitWidth + fs
    height: infoColumn.implicitHeight + fs*0.6
    radius: 3
    color: "#D0000000"
    border.color: pinned ? "#fff" : levelColor
    border.width: pinned ? 2 : 1

    Column {
        id: infoColumn
        anchors.centerIn: parent
        spacing: 1

        // callsign (or the hex when not reported) and the ICAO hex
        Row {
            spacing: info.fs*0.5
            Text {
                id: callsignText
                text: info.aircraft.callsign || info.aircraft.hex.toUpperCase()
                color: info.levelColor
                font: apx.font_narrow(info.fs, true)
            }
            Text {
                visible: info.aircraft.callsign.length > 0
                text: info.aircraft.hex.toUpperCase()
                color: "#aaa"
                font: apx.font_narrow(info.fs)
                anchors.baseline: callsignText.baseline
            }
        }
        Text {
            text: info.aircraft.categoryText + (info.aircraft.type ? "  " + info.aircraft.type : "")
            color: "#ccc"
            font: apx.font_narrow(info.fs)
        }
        // the baro altitude (the one compared with the unit) and the vertical speed
        // with the climb or descent icon (the narrow font has no arrow glyphs)
        Row {
            spacing: 0
            Text {
                text: info.aircraft.onGround ? "GND" : ("BARO " + info.traffic.altText(info.aircraft.altBaroM, info.nm))
                color: "#fff"
                font: apx.font_narrow(info.fs)
            }
            MaterialIcon {
                visible: !info.aircraft.onGround && Math.abs(info.aircraft.vsMs) > 0.5
                anchors.verticalCenter: parent.verticalCenter
                name: info.aircraft.vsMs > 0 ? "arrow-up-bold" : "arrow-down-bold"
                size: info.fs*0.9
                color: "#fff"
            }
            Text {
                visible: !info.aircraft.onGround && Math.abs(info.aircraft.vsMs) > 0.5
                text: info.traffic.vsText(Math.abs(info.aircraft.vsMs), info.nm)
                color: "#fff"
                font: apx.font_narrow(info.fs)
            }
        }
        // the altitude above the unit and the time to the proximity zone
        Text {
            visible: !isNaN(info.aircraft.dAltM) || isFinite(info.aircraft.tauS)
            text: (isNaN(info.aircraft.dAltM) ? "" : "\u0394" + info.traffic.altDiffText(info.aircraft.dAltM, info.nm) + "  ")
                  + (isFinite(info.aircraft.tauS) ? "\u03C4 " + info.traffic.tauText(info.aircraft.tauS) : "")
            color: info.levelColor
            font: apx.font_narrow(info.fs)
        }
        Text {
            text: (info.aircraft.gsKt > 0 ? info.traffic.spdText(info.aircraft.gsKt, info.nm) + "  " : "")
                  + info.traffic.distText(info.aircraft.distKm, info.nm) + "  "
                  + ("00"+Math.round(info.aircraft.brg)).slice(-3) + "\u00B0"
            color: "#aaa"
            font: apx.font_narrow(info.fs)
        }
    }
}
