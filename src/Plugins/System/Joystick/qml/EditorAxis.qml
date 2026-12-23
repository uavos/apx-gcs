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
import QtQuick.Controls
import QtQuick.Controls.Material

import Apx.Common

// Editor of a joystick axis: the script (as EditorText.qml)
// and the option to reset the axis when the joystick is lost.
Item {
    id: editor

    readonly property var resetFact: fact.child("reset")
    readonly property bool checked: resetFact && resetFact.value > 0
    readonly property bool hasScript: fact.text.trim() !== ""

    readonly property real boxSize: factButton.valueSize * 1.1

    implicitHeight: textInput.contentHeight + Style.spacing
    implicitWidth: field.implicitWidth + Style.spacing + boxSize

    Rectangle {
        id: field
        anchors.left: parent.left
        anchors.right: box.left
        anchors.rightMargin: Style.spacing
        anchors.top: parent.top
        anchors.bottom: parent.bottom

        implicitWidth: Math.max(textInput.contentWidth + Style.spacing, height * 2)

        radius: height / 10
        color: "#50000000"
        border.width: 0

        TextInput {
            id: textInput
            anchors.centerIn: parent
            clip: true
            focus: true

            width: field.width - 4

            horizontalAlignment: Text.AlignRight
            verticalAlignment: Text.AlignVCenter

            font: apx.font_narrow(factButton.valueSize)

            color: activeFocus ? Material.color(Material.Yellow) : Material.primaryTextColor
            text: fact.text

            activeFocusOnTab: true
            selectByMouse: true

            onEditingFinished: {
                fact.setValue(text)
                if (textInput.activeFocus)
                    factButton.forceActiveFocus()
            }
            onActiveFocusChanged: {
                if (activeFocus)
                    selectAll()
            }
        }
    }

    Rectangle {
        id: box
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: editor.boxSize
        height: width

        readonly property color accent: (editor.resetFact && editor.resetFact.modified)
                                        ? Material.color(Material.Yellow)
                                        : Material.color(Material.Green)

        radius: height / 6
        opacity: editor.hasScript ? 1 : 0.3
        color: editor.checked ? accent : "transparent"
        border.width: Math.max(1, height / 12)
        border.color: editor.checked
                      ? accent
                      : (boxArea.containsMouse ? Material.primaryTextColor : Material.secondaryTextColor)

        MaterialIcon {
            anchors.centerIn: parent
            visible: editor.checked
            name: "check-bold"
            size: box.height * 0.8
            color: "#000"
        }

        MouseArea {
            id: boxArea
            anchors.fill: parent
            anchors.margins: -Style.spacing / 2
            hoverEnabled: true
            // the option is saved with the script only
            onClicked: {
                if (editor.resetFact && editor.hasScript)
                    editor.resetFact.setValue(!editor.checked)
            }

            ToolTip.delay: 500
            ToolTip.timeout: 5000
            ToolTip.visible: containsMouse
            ToolTip.text: editor.checked
                          ? qsTr("Reset to zero when the joystick is disconnected")
                          : qsTr("Keep the last value when the joystick is disconnected")
        }
    }
}
