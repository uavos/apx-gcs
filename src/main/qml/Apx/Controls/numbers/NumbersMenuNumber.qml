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

import APX.Facts

Fact {
    id: number
    flags: Fact.Group

    property bool newItem: false

    // The editor is opened from a panel of tiles: options of tiles are shown.
    // In the other panels they are hidden, their values are kept as they are.
    property bool tiles: false

    property var data: ({})

    signal addTriggered()
    signal removeTriggered()

    Component.onCompleted: {
        load(data)
        updateTitle()
        updateDescr()
        mTitle.valueChanged.connect(updateTitle)
    }

    function load()
    {
        for(var i=0;i<size;++i){
            var f=child(i)
            var v=data[settingName(f)]
            if(f === mVisible && v === undefined)
                continue
            if(f === mAvg || f === mNautical){
                f.value=(v === true || v === "true")
                continue
            }
            if(f === mAvgWindow && v === undefined)
                continue
            f.value=v
        }
    }

    function save()
    {
        data={}
        for(var i=0;i<size;++i){
            var f=child(i)
            if(f === mVisible){
                data[settingName(f)]=!!f.value
                continue
            }
            if(f === mAvg || f === mNautical){
                if(f.value) data[settingName(f)]=true
                continue
            }
            if(f === mAvgWindow){
                if(mAvg.value) data[settingName(f)]=Number(f.value)
                continue
            }
            var s=f.text.trim()
            if(s === "") continue
            data[settingName(f)]=s
        }
        return data
    }

    function settingName(f)
    {
        var n=f.name
        if(n.includes("_"))
            return n.slice(0,n.indexOf("_"))
        return n
    }

    function updateTitle()
    {
        if(newItem)return
        title=mTitle.text?mTitle.text:mBind.text
    }

    function updateDescr()
    {
        //list non-zero values in descr
        var descrList=[]
        for(var i=0;i<size;++i){
            var f = child(i)
            if(!f.name) continue
            if(f.name === "title") continue
            if(f.tileOnly && !number.tiles) continue
            if(f === mNautical && !f.value) continue
            if(f.text === "") continue
            descrList.push(f.name.toUpperCase()+": "+f.text)
        }
        if(descrList.length>0)descr=descrList.join(", ")
        else descr=""
    }

    Fact {
        id: mFact
        title: qsTr("Binding")
        descr: qsTr("Fact value")
        flags: Fact.Int
        units: "mandala"
        onTextChanged: {
            if(value){
                mBind.setValue(text)
            }
            //value=null
        }
    }
    Fact {
        id: mBind
        name: "bind_num"
        title: qsTr("Expression")
        descr: "Math.atan(est.att.pitch/est.att.roll)"
        flags: Fact.Text
        onValueChanged: updateDescr()
    }
    Fact {
        id: mTitle
        name: "title_num"
        title: qsTr("Title")
        descr: qsTr("Label text")
        flags: Fact.Text
    }
    Fact {
        name: "prec"
        title: qsTr("Precision")
        descr: qsTr("Digits after decimal point")
        flags: Fact.Text
        onValueChanged: updateDescr()
    }
    Fact {
        name: "adv"
        title: qsTr("Advisory")
        descr: qsTr("Blue when true, no alerts")
        flags: Fact.Text
        onValueChanged: updateDescr()
    }
    Fact {
        name: "warn"
        title: qsTr("Warning")
        descr: qsTr("Expression for warning")
        flags: Fact.Text
        onValueChanged: updateDescr()
    }
    Fact {
        name: "alarm"
        title: qsTr("Alarm")
        descr: "value>1.8 || (value>0 && value<1)"
        flags: Fact.Text
        onValueChanged: updateDescr()
    }
    Fact {
        id: mVisible
        name: "visible_num"
        title: qsTr("Visible")
        descr: qsTr("Always visible")
        flags: Fact.Bool
        value: true
        onValueChanged: updateDescr()
    }
    Fact {
        name: "act"
        title: qsTr("Action")
        descr: "cmd.proc.action=proc_action_reset"
        flags: Fact.Text
        onValueChanged: updateDescr()
    }
    Fact {
        id: mAvg
        name: "avg"
        title: qsTr("Average")
        descr: qsTr("Show moving average of value")
        flags: Fact.Bool
        value: false
        onValueChanged: updateDescr()
    }
    Fact {
        id: mAvgWindow
        name: "avgt"
        title: qsTr("Average window")
        descr: qsTr("Moving average window in seconds")
        flags: Fact.Float
        units: "s"
        value: 5
        min: 0.1
        max: 3600
        precision: 1
        visible: mAvg.value
        onValueChanged: updateDescr()
    }
    // options of tiles
    Fact {
        property bool tileOnly: true
        name: "trend"
        title: qsTr("Trend window")
        descr: qsTr("History of the tile chart in seconds, 60 by default")
        flags: Fact.Text
        visible: number.tiles
        onValueChanged: updateDescr()
    }
    Fact {
        id: mRate
        property bool tileOnly: true
        name: "rate"
        title: qsTr("Rate")
        descr: qsTr("Expression shown by the arrow")
        flags: Fact.Text
        visible: number.tiles
        onValueChanged: updateDescr()
    }
    Fact {
        property bool tileOnly: true
        name: "ratet"
        title: qsTr("Rate window")
        descr: qsTr("The change per second is measured over this time in seconds, trend window by default")
        flags: Fact.Text
        visible: number.tiles && mRate.text.trim()===""
        onValueChanged: updateDescr()
    }
    Fact {
        id: mNautical
        property bool tileOnly: true
        name: "nautical"
        title: qsTr("Nautical units")
        descr: qsTr("Show the value in knots, feet or nautical miles below")
        flags: Fact.Bool
        value: false
        visible: number.tiles
        onValueChanged: updateDescr()
    }
    //actions
    Fact {
        flags: (Fact.Action | Fact.Apply)
        title: qsTr("Add")
        enabled: (newItem && mBind && mBind.value)?true:false
        icon: "plus-circle"
        onTriggered: {
            number.menuBack()
            addTriggered()
        }
    }
    Fact {
        flags: (Fact.Action | Fact.Remove | Fact.BackOnTrigger)
        title: qsTr("Remove")
        visible: !newItem
        icon: "delete"
        onTriggered: {
            removeTriggered()
            number.deleteFact()
        }
    }
}
