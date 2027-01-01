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
import QtQuick.Window
import QtQuick.Controls
import QtCore

import APX.Facts
import Apx.Application
import Apx.Common
// NumbersModel is not listed in the Apx.Controls module
import "qrc:/Apx/Controls/numbers"

/*
    Numbers window: the numbers of the ground station in a small window of their own.

    The plugin adds an entry to the Windows menu; the entry opens the window.

    The numbers are the ones of the other panels: the same sets, the same editor
    (the note button of the window), the same warnings and alarms. The window has a set
    selected of its own, "window" in the editor. As many numbers as needed are added.

    The view button switches how the numbers are laid out:
      rows    - line by line, as many in a line as the window is wide;
      columns - column by column, as many in a column as the window is high;
      matrix  - a set number of columns, chosen with the minus and plus buttons.
    Every number is as wide as the widest one, so the columns are always even. The size of
    the numbers is changed with the two size buttons. What does not fit is scrolled.
    The strip button puts the window at the right edge of the screen, as high as the screen
    and one number wide.
    The view, the size of the numbers, the size and the place of the window are kept.
*/

AppPlugin {
    id: plugin

    title: qsTr("Numbers")
    descr: qsTr("Numbers in a separate window")
    icon: "counter"

    // Entry of the Windows menu, next to the other windows: a switch, on while the window is open.
    property Fact button: Fact {
        name: "numberswindow"
        flags: Fact.Bool
        title: plugin.title
        descr: plugin.descr
        icon: plugin.icon
        parentFact: apx.windows
        // the menu is hidden until it has an entry: shown by the windows of the other
        // plugins as they are added, there may be none of them
        Component.onCompleted: apx.windows.visible = true
        onTriggered: plugin.open()
        onValueChanged: {
            if (value) plugin.open()
            else plugin.close()
        }
    }
    Connections {
        target: view
        function onActiveChanged() { plugin.button.value = view.active }
    }

    function open()
    {
        if (view.item) {
            // not every window system brings a minimized window back when it is activated
            if (view.item.window.visibility === Window.Minimized)
                view.item.window.showNormal()
            view.item.window.raise()
            view.item.window.requestActivate()
        } else {
            view.active = true
        }
    }
    function close()
    {
        if (view.item)
            view.item.window.close()
    }

    // kept between sessions
    Settings {
        id: prefs
        category: "NumbersWindow"
        property bool opened: false
        property int mode: 0      // 0 rows, 1 columns, 2 matrix
        property int columns: 2   // matrix
        property int size: 2      // size of the numbers, 0..sizeMax
        // The place of the window, once it was put somewhere. It may be negative:
        // a monitor to the left of the main one or above it
        property bool placed: false
        property int x: -1
        property int y: -1
        property int width: 360
        property int height: 200
    }

    readonly property int sizeMax: 12

    // the place kept is on a monitor that is there now
    function onScreen(x, y)
    {
        var screens = Qt.application.screens
        for (var i = 0; i < screens.length; ++i) {
            var s = screens[i]
            if (x >= s.virtualX && x < s.virtualX + s.width && y >= s.virtualY && y < s.virtualY + s.height)
                return true
        }
        return false
    }

    // a window left open is opened again with the ground station
    Connections {
        target: application
        function onLoadingFinished() { if (prefs.opened) plugin.open() }
    }

    // The window exists while it is open: closing it destroys it with everything in it.
    Loader {
        id: view
        active: false
        sourceComponent: Component {
            QtObject {
                property Window window: Window {
                    id: win

                    readonly property string callsign: apx.fleet.current ? apx.fleet.current.title : ""
                    title: plugin.title + (callsign ? " — " + callsign : "")

                    width: prefs.width
                    height: prefs.height
                    // one button wide: the buttons go to the next line in a narrow window
                    minimumWidth: toolSize + gap * 2
                    minimumHeight: toolSize * 3
                    color: "#000"
                    // Owned by the main window, as the other plugin windows are.
                    transientParent: application.window
                    visible: true

                    // closed by the operator, not with the ground station: not opened again then
                    onClosing: {
                        if (application.window && application.window.visible)
                            prefs.opened = false
                        Qt.callLater(function() { view.active = false })
                    }

                    // numbers: from the size of the instrument numbers up to 2.5 buttons high
                    readonly property real itemSize: Style.buttonSize * (0.7 + 0.15 * Math.max(0, Math.min(plugin.sizeMax, prefs.size)))
                    // buttons of the window
                    readonly property real toolSize: Style.buttonSize * 1.2
                    readonly property real gap: Style.spacing

                    Component.onCompleted: {
                        // a place kept by the versions before is never negative
                        if ((prefs.placed || (prefs.x >= 0 && prefs.y >= 0)) && plugin.onScreen(prefs.x, prefs.y)) {
                            x = prefs.x
                            y = prefs.y
                        }
                        prefs.opened = true
                        raise()
                        requestActivate()
                    }
                    // the place and the size are kept once the window rests
                    onXChanged: geometry.restart()
                    onYChanged: geometry.restart()
                    onWidthChanged: geometry.restart()
                    onHeightChanged: geometry.restart()
                    Timer {
                        id: geometry
                        interval: 500
                        onTriggered: {
                            if (win.visibility !== Window.Windowed)
                                return
                            prefs.placed = true
                            prefs.x = win.x
                            prefs.y = win.y
                            prefs.width = win.width
                            prefs.height = win.height
                        }
                    }

                    Rectangle {
                        anchors.fill: parent
                        color: win.color
                    }

                    // The numbers exist only while the window is not minimized. Under XWayland every
                    // frame drawn into a window that is not on screen holds the whole application for
                    // about a second, and the numbers change all the time.
                    Loader {
                        anchors.fill: parent
                        anchors.margins: win.gap
                        active: win.visibility !== Window.Minimized
                        sourceComponent: Component {
                            Item {
                                id: content

                                readonly property int mode: prefs.mode
                                // every number is as wide as the widest one: the columns are even
                                readonly property real cellWidth: {
                                    var w = 1
                                    for (var i = 0; i < grid.children.length; ++i)
                                        w = Math.max(w, grid.children[i].implicitWidth)
                                    return w
                                }
                                readonly property int fitColumns: Math.max(1, Math.floor((flick.width + win.gap) / (cellWidth + win.gap)))
                                readonly property int fitRows: Math.max(1, Math.floor((flick.height + win.gap) / (win.itemSize + win.gap)))

                                // a strip at the right edge of the screen: as high as the screen,
                                // one number wide
                                function strip()
                                {
                                    if (win.visibility !== Window.Windowed)
                                        win.showNormal()
                                    var area = application.windowWorkArea(win)
                                    if (area.width <= 0 || area.height <= 0)
                                        return
                                    var w = numbersModel.count > 0 ? cellWidth : win.toolSize * 4
                                    w = Math.min(area.width, Math.max(win.minimumWidth, Math.ceil(w + win.gap * 2)))
                                    prefs.mode = 0
                                    win.width = w
                                    win.height = area.height
                                    win.x = area.x + area.width - w
                                    win.y = area.y
                                }

                                NumbersModel {
                                    id: numbersModel
                                    settingsName: "window"
                                    itemHeight: win.itemSize
                                    fixedWidth: true
                                }

                                // a number never gets narrower by itself: made anew for another size
                                Connections {
                                    target: prefs
                                    function onSizeChanged() { resize.restart() }
                                }
                                Timer {
                                    id: resize
                                    interval: 1
                                    onTriggered: {
                                        numbersModel.loaded = false
                                        numbersModel.loadSettings()
                                    }
                                }

                                Flickable {
                                    id: flick
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.bottom: tools.top
                                    anchors.bottomMargin: win.gap
                                    clip: true
                                    boundsBehavior: Flickable.StopAtBounds
                                    contentWidth: grid.width
                                    contentHeight: grid.height
                                    ScrollBar.vertical: ScrollBar { width: 6 }
                                    ScrollBar.horizontal: ScrollBar { height: 6 }

                                    Grid {
                                        id: grid
                                        spacing: win.gap
                                        flow: content.mode === 1 ? Grid.TopToBottom : Grid.LeftToRight
                                        // Either the columns or the rows are set, the other is found
                                        // by the grid. Set one after another, not with two bindings:
                                        // the rows of one view and the columns of the next one, both
                                        // there for a moment, may have no room for all the numbers.
                                        readonly property int wantColumns: content.mode === 1 ? -1
                                                                         : content.mode === 2 ? prefs.columns
                                                                         : content.fitColumns
                                        readonly property int wantRows: content.mode === 1 ? content.fitRows : -1
                                        function shape()
                                        {
                                            if (wantColumns < 0) {
                                                columns = -1
                                                rows = wantRows
                                            } else {
                                                rows = -1
                                                columns = wantColumns
                                            }
                                        }
                                        onWantColumnsChanged: shape()
                                        onWantRowsChanged: shape()
                                        Component.onCompleted: shape()
                                        Repeater {
                                            model: numbersModel
                                            onItemAdded: (index, item) => {
                                                item.width = Qt.binding(function() { return content.cellWidth })
                                            }
                                        }
                                    }
                                }

                                Text {
                                    anchors.centerIn: flick
                                    width: flick.width
                                    visible: numbersModel.count <= 0
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.WordWrap
                                    color: "#808080"
                                    font: apx.font_narrow(win.toolSize * 0.6)
                                    text: qsTr("No numbers: add them with the button below")
                                }

                                Flow {
                                    id: tools
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    spacing: win.gap

                                    IconButton {
                                        size: win.toolSize
                                        iconName: "note-plus-outline"
                                        toolTip: qsTr("Edit display values")
                                        onTriggered: {
                                            // the editor is shown in the main window
                                            application.window.raise()
                                            application.window.requestActivate()
                                            numbersModel.edit()
                                        }
                                    }
                                    IconButton {
                                        size: win.toolSize
                                        iconName: "format-font-size-decrease"
                                        toolTip: qsTr("Smaller numbers")
                                        enabled: prefs.size > 0
                                        onTriggered: prefs.size = prefs.size - 1
                                    }
                                    IconButton {
                                        size: win.toolSize
                                        iconName: "format-font-size-increase"
                                        toolTip: qsTr("Larger numbers")
                                        enabled: prefs.size < plugin.sizeMax
                                        onTriggered: prefs.size = prefs.size + 1
                                    }
                                    IconButton {
                                        size: win.toolSize
                                        iconName: content.mode === 1 ? "view-column"
                                                : content.mode === 2 ? "view-grid"
                                                : "view-sequential"
                                        toolTip: qsTr("View") + ": "
                                                 + (content.mode === 1 ? qsTr("columns")
                                                  : content.mode === 2 ? qsTr("matrix")
                                                  : qsTr("rows"))
                                        onTriggered: prefs.mode = (prefs.mode + 1) % 3
                                    }
                                    IconButton {
                                        size: win.toolSize
                                        iconName: "dock-right"
                                        toolTip: qsTr("Strip at the right edge of the screen")
                                        onTriggered: content.strip()
                                    }
                                    IconButton {
                                        visible: content.mode === 2
                                        size: win.toolSize
                                        iconName: "minus"
                                        toolTip: qsTr("Less columns")
                                        enabled: prefs.columns > 1
                                        onTriggered: prefs.columns = prefs.columns - 1
                                    }
                                    Text {
                                        visible: content.mode === 2
                                        height: win.toolSize
                                        verticalAlignment: Text.AlignVCenter
                                        color: "#fff"
                                        font: apx.font_narrow(win.toolSize * 0.7)
                                        text: prefs.columns
                                    }
                                    IconButton {
                                        visible: content.mode === 2
                                        size: win.toolSize
                                        iconName: "plus"
                                        toolTip: qsTr("More columns")
                                        enabled: prefs.columns < 20
                                        onTriggered: prefs.columns = prefs.columns + 1
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
