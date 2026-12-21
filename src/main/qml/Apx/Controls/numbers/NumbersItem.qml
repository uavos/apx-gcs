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
import QtQuick.Controls.Material

import Apx.Common

ValueButton {
    id: control
    property bool light: false
    property bool fixedWidth: false

    alerts: true
    normalColor: light?"#d9141a20":normalColor
    activeColor: Qt.darker(Material.color(Material.LightBlue),1.5)

    leftPadding: light?height*0.15:padding+1
    rightPadding: leftPadding

    // on the map: the standard background is almost transparent when the button is disabled
    Component {
        id: mapBackground
        Rectangle {
            radius: control.height*0.12
            color: control.color
            border.width: 1
            border.color: (control.enabled && control.hovered)?"#60ffffff":"#20ffffff"
        }
    }

    property string title: fact?fact.name:""
    text: title

    // moving average of the value over the last avgWindow seconds
    property bool avgEnabled: false
    property real avgWindow: 0 // seconds
    property var avgValue

    property var _avgSamples: [] // [{t: ms, v: value}]
    property real _avgSum: 0

    function avgPush(x)
    {
        x=Number(x)
        if(!isFinite(x)) return
        var now=Date.now()
        _avgSamples.push({"t": now, "v": x})
        _avgSum+=x
        _avgTrim(now)
        avgValue=_avgSum/_avgSamples.length
    }

    // drop samples older than the window, keep at least the last one
    function _avgTrim(now)
    {
        var expired=now-avgWindow*1000
        while(_avgSamples.length>1 && _avgSamples[0].t<expired)
            _avgSum-=_avgSamples.shift().v
    }

    // the averaged values, to continue the average in another item with the same window
    function avgState()
    {
        return _avgSamples.slice()
    }
    function avgRestore(samples)
    {
        if(!(samples instanceof Array) || samples.length<=0) return
        _avgSamples=samples.slice()
        var sum=0
        for(var i=0;i<_avgSamples.length;++i)
            sum+=_avgSamples[i].v
        _avgSum=sum
        _avgTrim(Date.now())
        avgValue=_avgSum/_avgSamples.length
    }

    // cleanup when values stop coming, also recompute sum to avoid float drift
    Timer {
        running: control.avgEnabled
        interval: 1000
        repeat: true
        onTriggered: {
            control._avgTrim(Date.now())
            var sum=0
            for(var i=0;i<control._avgSamples.length;++i)
                sum+=control._avgSamples[i].v
            control._avgSum=sum
            control.avgValue=sum/control._avgSamples.length
        }
    }

    // reserve space for minus sign, so the width doesn't jump when value sign changes
    readonly property real signWidth: /^\d/.test(value)?_signMetrics.advanceWidth:0
    property TextMetrics _signMetrics: TextMetrics {
        font: apx.font_narrow(control.valueSize)
        text: "-"
    }
    defaultWidth: Math.min(maximumWidth, Math.max(height, Math.max(minimumWidth, implicitContentWidth + signWidth + leftPadding+rightPadding)))

    //ensure width only grows
    Component.onCompleted: {
        if(light)
            background=mapBackground.createObject(control)
        if(fixedWidth){
            implicitWidth=height
        }else{
            implicitWidth=defaultWidth
        }
        updateWidth()
    }

    /*Connections {
        id: _con
        target: control
        //enabled: false
        function onDefaultWidthChanged(){ updateWidth() }
        function onModelChanged(){ updateWidth() }
    }*/

    function updateWidth()
    {
        if(fixedWidth){
            if(implicitWidth<defaultWidth){
                implicitWidth=Qt.binding(function(){return defaultWidth})
            }
            if(model && model.minimumWidth<defaultWidth){
                model.minimumWidth=defaultWidth
            }
        }else{
            if(implicitWidth<defaultWidth){
                implicitWidth=defaultWidth
            }
        }
    }

    onDefaultWidthChanged: timerWidthUpdate.start()
    property Timer timerWidthUpdate: Timer {
        //running: true
        interval: 100
        onTriggered: {
            updateWidth()
            interval=0
        }
    }

    //update model minimum width
    property var model
    onModelChanged: if(model && fixedWidth){
        minimumWidth=Qt.binding(function(){return model.minimumWidth})
        timerWidthUpdate.start()
    }
}
