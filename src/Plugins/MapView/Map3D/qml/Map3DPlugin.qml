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
import Apx.Application

// The 3D map (see Map3DMap.qml) in place of the flat one: over the map itself,
// under its credit and everything else of the mission planner
AppPlugin {
    id: plugin

    readonly property bool shown: fact ? fact.show3d : false

    // the flat map, known when the mission planner is there
    property var flatMap: null
    // what the view shows, told by it while it lives
    property var viewCenter
    property real viewZoom: NaN

    // The plugin itself is given by C++ (Fact::loadQml). It is not taken from apx.tools:
    // this file is loaded before the plugin gets there
    sourceComponent: Component { Map3DMap { map3d: plugin.fact; host: plugin } }

    visible: shown
    z: -0.8

    uiComponent: "missionPlanner"
    onConfigure: {
        parent = ui.missionPlanner
        anchors.fill = parent
        flatMap = ui.map
    }

    // The flat map is under the view: not drawn, and asks no tiles meanwhile.
    // Kept here, not in the view: this item stays, and gives the map back when the view is gone
    Binding {
        target: plugin.flatMap
        property: "visible"
        value: false
        when: plugin.shown && plugin.status === Loader.Ready
        restoreMode: Binding.RestoreBindingOrValue
    }

    // What other plugins draw on the map is theirs to draw over this one too. As the flat map
    // is known to them as ui.map, this item is known as ui.map3d: a plugin puts a layer of
    // its own into it (an AppPlugin with uiComponent "map3d" and this item as its parent),
    // and places its marks by the view. The item stays while the view comes and goes
    //   view              the Map3DView while the 3D map is shown, or null
    //   revision          another every time the picture moves: marks are placed again
    //   project(lat, lon, hmsl)   place of a point on this item: x, y, and z > 0 when it
    //                             is in front of the camera
    //   groundHeight(lat, lon)    height of the ground above the sea [m], NaN while not known
    //   setShape(name, parts)     a shape for the bodies of the plugin, in triangles:
    //                             see Map3DView::setShape
    //   setModels(name, list)     bodies in the scene: a list of
    //                             {shape, lat, lon, hmsl, yaw, color, scale}; an empty
    //                             list removes them
    //   deselectItems()           no item of the mission is left chosen
    //   itemSelected()            a signal: an item of the mission is chosen
    //   setLine(name, path, color, width)   a line in the scene: a path of coordinates with
    //                             altitudes above the sea, kept while the view comes and
    //                             goes; an empty path removes it
    Item {
        id: layers
        anchors.fill: parent
        z: 1 // over the view and its marks
        clip: true // a mark of a place above the view is not drawn over what is there
        visible: plugin.shown && view !== null

        readonly property var view: plugin.item ? plugin.item.view3d : null
        readonly property int revision: view ? view.revision : 0

        function project(lat, lon, hmsl)
        {
            return view ? view.project(lat, lon, hmsl) : Qt.vector3d(0, 0, -1)
        }
        function groundHeight(lat, lon)
        {
            return view ? view.groundHeight(lat, lon) : NaN
        }

        // the lines are given to every view anew: it is made each time the 3D map is shown
        property var lines: ({})
        function setLine(name, path, color, width)
        {
            if(path && path.length > 1) lines[name] = {path: path, color: color, width: width > 0 ? width : 1.5}
            else delete lines[name]
            if(!view) return
            if(lines[name]) view.setLine(name, path, lines[name].color, lines[name].width)
            else view.removeLine(name)
        }
        // Bodies of a plugin in the scene, of the shapes it gives: the 3D map knows nothing
        // of what they are. Kept as the lines are
        property var shapes: ({})
        function setShape(name, parts)
        {
            if(parts && parts.length > 0) shapes[name] = parts
            else delete shapes[name]
            if(view) view.setShape(name, shapes[name] ? parts : [])
        }
        property var models: ({})
        function setModels(name, list)
        {
            if(list && list.length > 0) models[name] = list
            else delete models[name]
            if(view) view.setModels(name, models[name] ? list : [])
        }
        onViewChanged: {
            if(!view) return
            for(var name in lines)
                view.setLine(name, lines[name].path, lines[name].color, lines[name].width)
            for(var s in shapes)
                view.setShape(s, shapes[s])
            for(var m in models)
                view.setModels(m, models[m])
        }

        // no item of the mission is left chosen: for a plugin that has a choice of its own
        function deselectItems()
        {
            if(plugin.fact) plugin.fact.deselectItems()
        }
        // and the other way: an item of the mission is chosen, by its mark or anywhere else
        signal itemSelected()
        Connections {
            target: plugin.fact
            function onItemSelected(){ layers.itemSelected() }
        }

        Component.onCompleted: application.registerUiComponent(layers, "map3d")
    }

    // the flat map is left on what the view showed
    onShownChanged: {
        if(shown || !flatMap) return
        if(!viewCenter || !viewCenter.isValid || !isFinite(viewZoom)) return
        flatMap.centerOn(viewCenter)
        flatMap.zoomLevel = Math.max(flatMap.minimumZoomLevel, Math.min(flatMap.maximumZoomLevel, viewZoom))
    }
}
