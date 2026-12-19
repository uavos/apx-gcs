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
import QtQuick.Controls
import QtQuick.Controls.Material

import Apx.Common

RowLayout {

    readonly property var f_mode: mandala.cmd.proc.mode


    property real buttonHeight: root.buttonHeight*0.9

    SwipeView {
        id: pagesView
        Layout.fillHeight: true
        Layout.fillWidth: true
        clip: true
        interactive: false
        //currentIndex: 0
        orientation: Qt.Vertical
        spacing: height/2
        Repeater {
            model: pagesModel
            Rectangle {
                color: "#000"
                border.width: 0
                width: pagesView.width
                height: pagesView.height
                property bool active: SwipeView.isCurrentItem
                Loader {
                    asynchronous: true
                    active: parent.active //|| SwipeView.isNextItem || SwipeView.isPreviousItem
                    width: pagesView.width
                    height: pagesView.height
                    source: model.source ? model.source : "Page"+name+".qml"
                }
            }
        }
    }

    ListView {
        id: plistView
        Layout.alignment: Qt.AlignTop
        implicitHeight: contentHeight
        implicitWidth: buttonHeight
        spacing: buttonSpacing
        clip: true
        model: pagesModel
        delegate: TextButton {
            size: buttonHeight
            text: name
            highlighted: pagesView.currentIndex==index
            onTriggered: pagesView.currentIndex=index
        }
    }

    property string mode: f_mode.text
    onModeChanged: {
        for(var i=0;i<pagesModel.count;++i){
            if(pagesModel.get(i).mode.indexOf(mode)<0) continue
            pagesView.currentIndex=i
            return
        }
        pagesView.currentIndex=0
    }

    ListModel {
        id: pagesModel
        ListElement { name: "UV"; mode: "UAV"; source: "" }
        ListElement { name: "RC"; mode: "EMG,RPV"; source: "" }
        ListElement { name: "FL"; mode: ""; source: "" }
    }

    // pages registered by plugins via groundControl.addControlPage()
    readonly property var pluginPages: (typeof(groundControl) !== 'undefined' && groundControl.controlPages) ? groundControl.controlPages : []
    onPluginPagesChanged: updatePages()
    Component.onCompleted: updatePages()
    // A page is known by its name and source. The rows of the pages already shown are kept:
    // removing a row would destroy its loaded page with its state and move the current index.
    function pageRow(name, source)
    {
        for(var i=0;i<pagesModel.count;++i){
            var r = pagesModel.get(i)
            if(r.source && r.source===source && r.name===name)
                return i
        }
        return -1
    }
    function updatePages()
    {
        var pages = []
        for(var j=0;j<pluginPages.length;++j){
            var p = pluginPages[j]
            pages.push({ "name": String(p.name), "mode": p.mode ? String(p.mode) : "", "source": String(p.source) })
        }
        // rows of the pages which are not registered anymore (the built-in ones have no source)
        for(var i=pagesModel.count-1;i>=0;--i){
            var r = pagesModel.get(i)
            if(!r.source)
                continue
            var found = false
            for(var k=0;k<pages.length && !found;++k)
                found = pages[k].source===r.source && pages[k].name===r.name
            if(!found)
                pagesModel.remove(i)
        }
        // new pages are appended, the known ones only get their mode updated
        for(var n=0;n<pages.length;++n){
            var row = pageRow(pages[n].name, pages[n].source)
            if(row<0)
                pagesModel.append(pages[n])
            else if(pagesModel.get(row).mode!==pages[n].mode)
                pagesModel.setProperty(row, "mode", pages[n].mode)
        }
    }
}
