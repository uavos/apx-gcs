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

// What falls on a place of the precipitation picture: rain streaks, snow flakes, both for
// sleet, a lightning bolt over the rain for a thunderstorm. The stronger the precipitation,
// the more of them and the faster they fall. A still picture when not running.
// Animators only: they are moved by the render thread
Item {
    id: fall

    property real rate: 0  // mm/h
    property int kind: 0   // PrecipKind: 0 rain, 1 snow, 2 sleet, 3 thunderstorm
    property real size: 24
    property bool running: true

    readonly property int count: rate >= 2 ? 3 : 2
    // snow falls slower than rain
    readonly property int period: (kind === 1 ? 2600 : 1100) - Math.min(500, rate*50)
    readonly property real travel: size*0.7
    readonly property real phase: Math.random() // the places do not blink together

    width: size
    height: size

    Repeater {
        model: fall.count
        Item {
            id: drop
            readonly property bool flake: fall.kind === 1 || (fall.kind === 2 && index === 1)
            readonly property real from: fall.height/2 - fall.travel/2 - height/2
            readonly property real to: fall.height/2 + fall.travel/2 - height/2
            // spread across; still: staggered down
            x: fall.width/2 + (index - (fall.count - 1)/2)*fall.size*0.36 - width/2
            y: from + (to - from)*((index*0.4 + 0.2) % 1)
            width: fall.size*0.4
            height: fall.size*0.4
            opacity: fall.running ? 0 : 1

            // a streak slanted by the wind
            Rectangle {
                visible: !drop.flake
                anchors.centerIn: parent
                width: Math.max(3, fall.size*0.15)
                height: fall.size*0.45
                radius: width/2
                rotation: 14
                color: "#fff"
                border.color: "#70000000"
                border.width: 1
            }
            MaterialIcon {
                visible: drop.flake
                anchors.centerIn: parent
                name: "snowflake"
                size: fall.size*0.5
                color: "#fff"
                style: Text.Outline
                styleColor: "#70000000"
            }

            ParallelAnimation {
                id: run
                loops: Animation.Infinite
                YAnimator { target: drop; from: drop.from; to: drop.to; duration: fall.period }
                SequentialAnimation {
                    OpacityAnimator { target: drop; from: 0; to: 1; duration: fall.period*0.25 }
                    OpacityAnimator { target: drop; from: 1; to: 1; duration: fall.period*0.45 }
                    OpacityAnimator { target: drop; from: 1; to: 0; duration: fall.period*0.3 }
                }
            }
            // one after another
            Timer {
                interval: 1 + ((fall.phase + index/fall.count) % 1)*fall.period
                running: fall.running
                onTriggered: run.start()
            }
            readonly property bool on: fall.running
            onOnChanged: if(!on){ run.stop(); opacity = 1; y = from + (to - from)*((index*0.4 + 0.2) % 1) }
        }
    }

    // thunderstorm
    MaterialIcon {
        id: bolt
        visible: fall.kind === 3
        anchors.horizontalCenter: parent.horizontalCenter
        y: -height*0.55
        name: "lightning-bolt"
        size: fall.size*0.8
        color: "#FFD60A"
        style: Text.Outline
        styleColor: "#90000000"
        SequentialAnimation {
            running: bolt.visible && fall.running
            loops: Animation.Infinite
            PauseAnimation { duration: 600 + fall.phase*1800 }
            OpacityAnimator { target: bolt; from: 1; to: 0.15; duration: 90 }
            OpacityAnimator { target: bolt; from: 0.15; to: 1; duration: 90 }
            OpacityAnimator { target: bolt; from: 1; to: 0.15; duration: 90 }
            OpacityAnimator { target: bolt; from: 0.15; to: 1; duration: 200 }
            PauseAnimation { duration: 1500 }
        }
    }
}
