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

// Wind streaks through a route point. The item is turned by its owner: up is where the
// wind blows to. The stronger the wind, the faster they run.
// Animators only: they are moved by the render thread, the bindings of the map are not run
Item {
    id: flow

    property real speed: 0      // m/s
    property color color: "#fff"
    property real size: 20      // of the point mark
    property bool running: true

    readonly property int period: Math.max(500, Math.min(2600, 2600 - speed*110))
    readonly property real travel: size*1.5
    readonly property real phase: Math.random() // the points do not blink together

    width: size
    height: size

    Repeater {
        model: 2
        Rectangle {
            id: streak
            readonly property real from: flow.height/2 + flow.travel/2 - height/2
            readonly property real to: flow.height/2 - flow.travel/2 - height/2
            x: flow.width/2 + (index ? 1 : -1)*flow.size*0.45 - width/2
            y: from
            width: Math.max(1.5, flow.size*0.1)
            height: flow.size*0.5
            radius: width/2
            color: flow.color
            opacity: 0

            ParallelAnimation {
                id: run
                loops: Animation.Infinite
                YAnimator { target: streak; from: streak.from; to: streak.to; duration: flow.period }
                SequentialAnimation {
                    OpacityAnimator { target: streak; from: 0; to: 0.9; duration: flow.period*0.3 }
                    OpacityAnimator { target: streak; from: 0.9; to: 0.9; duration: flow.period*0.3 }
                    OpacityAnimator { target: streak; from: 0.9; to: 0; duration: flow.period*0.4 }
                }
            }
            // the second streak half a period after the first
            Timer {
                interval: 1 + ((flow.phase + index*0.5) % 1)*flow.period
                running: flow.running
                onTriggered: run.start()
            }
            readonly property bool on: flow.running
            onOnChanged: if(!on){ run.stop(); opacity = 0 }
        }
    }
}
