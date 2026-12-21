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

import QtQml.Models
import QtQuick.Controls
import QtQuick.Controls.Material

import Apx.Menu
import Apx.Common

import APX.Facts

ObjectModel {
    id: model

    property real minimumWidth: 0
    property real itemHeight: Style.buttonSize

    property bool light: false
    property bool fixedWidth: false

    // show numbers as tiles with history charts (NumbersTile) of this width
    property bool tiles: false
    property real itemWidth: itemHeight*2
    // tiles: size of the tile contents
    property real unitSize: itemHeight/3
    // tiles: some number of the shown set has the second line with nautical units
    property bool nauticalRow: false

    property string settingsName: "default"


    property var defaults: [
    ]

    function loadSettings()
    {
        var list=defaults
        var activeFile=application.prefs.loadValue(settingsName, "numbers/active", "")
        var fileNames=application.prefs.files("numbers-*.json")
        var sets=[]
        for(var i=0;i<fileNames.length;++i){
            var fileName=fileNames[i]
            var f=application.prefs.loadFile(fileName)
            try {
                var set=f?JSON.parse(f):{}
                if(!(set.values && (set.values instanceof Array)))
                    continue
                set.fileName=fileName
                sets.push(set)
            } catch(e) {
                console.warn("Can't parse "+fileName+": "+e)
            }
        }
        if(sets.length>0){
            // no active set for this panel: keep defaults
            for(i=0;i<sets.length;++i){
                if(sets[i].fileName===activeFile){
                    list=sets[i].values
                    break
                }
            }
        }else if(fileNames.length===0){
            // Backward compatibility until the old configuration is saved.
            var legacyFile=application.prefs.loadFile("numbers.json")
            try {
                var json=legacyFile?JSON.parse(legacyFile):{}
                if(json.sets && json.active){
                    var legacySet=json.sets[json.active[settingsName]]
                    if(legacySet && legacySet.values && (legacySet.values instanceof Array))
                        list=legacySet.values
                }
            } catch(e) {
                console.warn("Can't parse numbers.json: "+e)
            }
        }
        // keep the items (and their history) when nothing has changed for this panel
        var listJson=JSON.stringify(list)
        if(loaded && listJson===loadedList)
            return
        loaded=true
        loadedList=listJson
        updateNumbers(list)
    }

    property bool loaded: false
    property string loadedList

    // sets are shared by all panels: reload when any panel saves them.
    // The editor writes several files and the active set in one go, reload once after that.
    property Connections prefsConnection: Connections {
        target: application.prefs
        function onFileChanged(name) {
            if(name.startsWith("numbers"))
                reloadTimer.restart()
        }
    }
    property Timer reloadTimer: Timer {
        interval: 1
        onTriggered: model.loadSettings()
    }

    Component.onCompleted: {
        loadSettings()
    }

    property var objList: [ ]
    function setupEventObject(obj)
    {
        function update()
        {
            var index=0
            while(index<model.count && model.get(index)!==obj)
                ++index
            if(obj.active || obj.warning || obj.error){
                if(index===model.count)
                    model.append(obj)
            }else if(index<model.count){
                model.remove(index)
            }
        }
        obj.activeChanged.connect(update)
        obj.warningChanged.connect(update)
        obj.errorChanged.connect(update)
        update()
    }

    function updateNumbers(list)
    {
        // tiles keep the history of their charts when they are recreated
        var history={}
        for(var h in objList){
            var o=objList[h]
            if(!(o && o.historyKey && o.saveHistory))
                continue
            if(!history[o.historyKey])
                history[o.historyKey]=[]
            history[o.historyKey].push(o.saveHistory())
        }
        clearObjList()
        model.clear()
        var nautical=false
        for(var k in list){
            if(list[k].nautical===true || list[k].nautical==="true")
                nautical=true
        }
        nauticalRow=model.tiles && nautical
        model.minimumWidth=itemHeight*3
        var eventObjects=[]
        for(var i in list){
            var n=list[i]
            //console.log(n.bind)
            var s="import QtQuick; "+(model.tiles?"NumbersTile":"NumbersItem")+" {"
            s+="light: "+light+";"
            s+="fixedWidth: "+model.fixedWidth+";"

            // moving average: conditions and displayed value use the averaged value
            var avgt=parseFloat(n.avgt) // may contain units, i.e. "10 s"
            var avg=(n.avg===true || n.avg==="true") && avgt>0
            var cv=avg?"avgValue":"v"
            if(n.adv)s+="active: (function(value){return ("+n.adv+")})("+cv+");"
            if(n.warn)s+="warning: (function(value){return ("+n.warn+")})("+cv+");"
            if(n.alarm)s+="error: (function(value){return ("+n.alarm+")})("+cv+");"

            var f=null
            if(!(n.bind.match(/[\(\+!*]/) || n.bind.includes(".value")))
                f=apx.fleet.current.mandala.fact(n.bind, true)
            if(f){
                s+="fact: mandala."+f.mpath()+";"
                s+="property var v: fact?fact.value:undefined"+";"
            }else{
                s+="property var v: "+n.bind+";"
            }
            var rateFact=null
            if(model.tiles){
                s+="chartValue: "+(avg?"(avgValue===undefined?v:avgValue)":"v")+";"
                if(n.rate){
                    s+="rateCustom: true;"
                    s+="rateValue: (function(value){return ("+n.rate+")})("+cv+");"
                    // a single fact: its units are shown
                    if(n.rate.match(/^[a-z]\w*(\.\w+)+$/) && !n.rate.includes(".value"))
                        rateFact=apx.fleet.current.mandala.fact(n.rate, true)
                }
            }
            if(avg){
                s+="avgEnabled: true;"
                s+="avgWindow: "+avgt+";"
                s+="onVChanged: avgPush(v);"
                s+="Component.onCompleted: avgPush(v);"
            }
            if(n.prec){
                if(avg) s+="value: (avgValue===undefined?Number(v):avgValue).toFixed("+n.prec+");"
                else s+="value: v.toFixed("+n.prec+")"+";"
            }else if(avg){
                s+="value: (avgValue===undefined?Number(v):avgValue).toFixed(fact&&fact.precision>=0?fact.precision:2);"
            }else if(!f){
                s+="value: v;"
            }
            // on the map only an action makes the number a button
            if(n.act || (!(light || model.tiles) && (n.adv || n.warn || n.alarm))){
                s+="enabled: true;"
                s+="onTriggered: {"+n.act+"}"
                s+="HoverHandler {acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad; cursorShape: Qt.PointingHandCursor}"
            }
            s+="}"
            var obj = Qt.createQmlObject(s,model);

            obj.model=model

            /*if(model.fixedWidth){
                obj.model=model
                obj.minimumWidth=Qt.binding(function(){return model.minimumWidth})
            }else{
                obj.implicitWidth=Qt.binding(function(){return Math.max(obj.defaultWidth, obj.width)})
            }*/

            obj.height=Qt.binding(function(){return itemHeight})
            if(model.tiles){
                obj.width=Qt.binding(function(){return itemWidth})
                obj.unitSize=Qt.binding(function(){return unitSize})
                obj.nauticalRow=Qt.binding(function(){return nauticalRow})
                if(rateFact)
                    obj.rateUnits=rateFact.units
            }
            for(var p in n){
                if(p==="visible")continue
                if(typeof(obj[p])=='undefined')continue
                if(n[p]==="")continue
                obj[p]=n[p]
            }
            if(model.tiles){
                obj.historyKey=n.bind+"|"+(avg?avgt:"")
                var saved=history[obj.historyKey]
                if(saved && saved.length>0)
                    obj.restoreHistory(saved.shift())
            }
            objList.push(obj)
            if(n.visible === false)
                eventObjects.push(obj)
            else
                model.append(obj)
        }
        for(i in eventObjects)
            setupEventObject(eventObjects[i])
    }

    function clearObjList()
    {
        for(var i in objList){
            objList[i].destroy()
            delete objList[i]
        }
    }

    //EDITOR
    property Popup popup
    function edit()
    {
        if(popup)return

        var c=Qt.createComponent("NumbersMenuPopup.qml",Component.PreferSynchronous,ui.window)
        if (c.status === Component.Ready) {
            var obj = c.createObject(ui.window,{
                                         "defaults": model.defaults,
                                         "settingsName": model.settingsName,
                                         "tiles": model.tiles
                                     })
            popup=obj
            popup.accepted.connect(loadSettings)
            popup.open()
        }else{
            console.log(c.errorString())
        }
    }

}
