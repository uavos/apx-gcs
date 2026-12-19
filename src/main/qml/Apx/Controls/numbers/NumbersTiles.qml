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
import QtQuick.Layouts
import QtCore

import Apx.Common

// Row of number tiles with history charts (see NumbersTile), scrolls horizontally.
RowLayout {
    id: control
    spacing: Style.spacing

    property real itemSize: Style.buttonSize
    // one more line below the value when some number of the set shows nautical units
    readonly property real tileHeight: itemSize*(numbersModel.nauticalRow?3.7:3)
    readonly property real tileWidth: itemSize*5.55

    property bool showEditButton: true
    property alias settingsName: numbersModel.settingsName
    property alias defaults: numbersModel.defaults
    property alias model: numbersModel

    // tiles are shown, kept between sessions. Hidden until the operator opens them:
    // they are for test flights and telemetry analysis, not for everyday operation.
    property bool expanded: false

    Settings {
        category: "Layout"
        property alias numbersTiles: control.expanded
    }

    NumbersModel {
        id: numbersModel
        itemHeight: control.tileHeight
        itemWidth: control.tileWidth
        unitSize: control.itemSize
        tiles: true
    }

    ColumnLayout {
        Layout.alignment: Qt.AlignBottom
        Layout.fillWidth: false
        spacing: Style.spacing

        Loader {
            active: control.showEditButton && control.expanded
            visible: active
            sourceComponent: IconButton {
                size: control.itemSize
                iconName: "note-plus-outline"
                toolTip: qsTr("Edit display values")
                onTriggered: numbersModel.edit()
                opacity: ui.effects?(hovered?1:0.5):1
            }
        }
        IconButton {
            size: control.itemSize
            iconName: control.expanded?"chevron-down":"chart-line"
            toolTip: control.expanded?qsTr("Hide number tiles"):qsTr("Show number tiles")
            onTriggered: control.expanded=!control.expanded
            opacity: ui.effects?(hovered?1:0.5):1
        }
    }

    // not wider than the tiles: the map stays reachable to the right of them,
    // shrinks and scrolls when there is not enough room
    Item {
        id: view
        visible: control.expanded
        Layout.alignment: Qt.AlignBottom
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: contentWidth
        Layout.maximumWidth: contentWidth
        implicitHeight: control.tileHeight

        readonly property real contentWidth: numbersModel.count>0
                                             ? numbersModel.count*(control.tileWidth+list.spacing)-list.spacing
                                             : 0
        readonly property bool scrollable: contentWidth>width+1

        ListView {
            id: list
            anchors.fill: parent
            orientation: ListView.Horizontal
            spacing: Style.spacing
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: view.scrollable
            model: numbersModel
        }

        IconButton {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            visible: view.scrollable && !list.atXBeginning
            size: control.itemSize
            iconName: "chevron-left"
            opacity: hovered?1:0.7
            onTriggered: list.flick(view.width*3, 0)
        }
        IconButton {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: view.scrollable && !list.atXEnd
            size: control.itemSize
            iconName: "chevron-right"
            opacity: hovered?1:0.7
            onTriggered: list.flick(-view.width*3, 0)
        }
    }
}
