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
import QtLocation

import QtQuick.Controls

import Apx.Common

import Apx.Map.Fleet
import Apx.Map.Mission
import Apx.Map.Navigation

Control {
    id: control

    property bool showFleet: true
    property bool showMission: showFleet
    property bool showNavigation: showFleet

    property bool showWind: showNavigation
    property bool showScale: showNavigation
    property bool showInfo: showNavigation


    property alias map: mapView

    signal mapBackgroundItemLoaded(var item)

    // width of the map credit in the bottom right corner, for the controls to leave it free
    readonly property real creditsWidth: credits.visible ? credits.width + Style.spacing : 0

    //internal
    property var mapPlugin: apx.tools.missionplanner

    // tiles loader: resolves the map settings to a map there is, says its credit
    readonly property var tiles: (apx.tools && apx.tools.location) ? apx.tools.location : null

    // Map plugins of Qt Location other than the tiles loader's own ("default"): "osm",
    // "itemsoverlay" and third party ones, listed in the settings after the providers of the
    // tiles loader. Providers that plugins add to the tiles loader are among the loader's own.
    property var mapPlugins: []
    // the map plugin the map is created with: it can't be changed while the map is
    property string mapPluginName: "default"
    readonly property bool ownMap: mapPluginName === "default"
    // the map plugin the settings ask for
    readonly property string mapPluginWanted: {
        var provider = mapPlugin.prefs.provider.text.trim()
        return mapPlugins.indexOf(provider) >= 0 ? provider : "default"
    }

    function pluginMapTypes()
    {
        var types = []
        for(var i in mapView.supportedMapTypes)
            types.push(mapView.supportedMapTypes[i].description)
        return types
    }

    // map settings are given to the tiles loader as they are changed
    readonly property string tilesSettings: [
        mapPlugin.prefs.provider.text,
        mapPlugin.prefs.maptype.text
    ].join("\n")
    // not from the handler itself: the settings are written there, a binding loop
    onTilesSettingsChanged: Qt.callLater(updateTiles)

    function updateTiles()
    {
        var prefs = mapPlugin.prefs
        var provider = prefs.provider.text.trim()
        var foreign = mapPlugins.indexOf(provider) >= 0
        var i

        if(tiles && !foreign) tiles.setMap(provider, prefs.maptype.text)

        // what there is to choose of: the providers of the tiles loader, then the other map plugins
        var providers = []
        if(tiles) for(i in tiles.mapProviders) providers.push(tiles.mapProviders[i])
        for(i in mapPlugins) providers.push(mapPlugins[i])
        prefs.provider.enumStrings = providers

        if(foreign) {
            // map types of a third party plugin are what its map says, once the map is created with it
            if(mapPluginName !== provider) return
            var types = pluginMapTypes()
            prefs.maptype.enumStrings = types
            if(types.length > 0 && types.indexOf(prefs.maptype.text) < 0) prefs.maptype.value = types[0]
            return
        }
        if(!tiles) return

        // names of before are replaced with what they are resolved to
        prefs.maptype.enumStrings = tiles.mapTypes
        if(provider !== tiles.mapProvider) prefs.provider.value = tiles.mapProvider
        if(prefs.maptype.text !== tiles.mapType) prefs.maptype.value = tiles.mapType
    }

    // providers are added to the tiles loader as plugins are loaded
    Connections {
        target: tiles
        function onMapsChanged() { Qt.callLater(updateTiles) }
    }

    // report visible map area to the tiles loader: it tells the plugins that download an area
    Timer {
        id: areaUpdateTimer
        interval: 300
        onTriggered: {
            if(!tiles) return
            var r = mapView.visibleRegion.boundingGeoRectangle()
            tiles.setVisibleArea(r.topLeft.latitude, r.topLeft.longitude,
                                 r.bottomRight.latitude, r.bottomRight.longitude,
                                 Math.floor(mapView.zoomLevel))
        }
    }
    Connections {
        target: mapView
        function onCenterChanged() { areaUpdateTimer.restart() }
        function onZoomLevelChanged() { areaUpdateTimer.restart() }
        function onWidthChanged() { areaUpdateTimer.restart() }
        function onHeightChanged() { areaUpdateTimer.restart() }
        function onBearingChanged() { areaUpdateTimer.restart() }
        function onTiltChanged() { areaUpdateTimer.restart() }
        function onActiveMapTypeChanged() { areaUpdateTimer.restart() }
    }
    Component.onCompleted: areaUpdateTimer.restart()

    background: Item {
        id: mapTilesItem
        anchors.fill: parent
        layer.enabled: ui.effects
        layer.effect: ShaderEffect {
            fragmentShader: Qt.resolvedUrl("/shaders/vignette.frag.qsb")
        }

        MapItemsOverlay {
            id: mapView
            anchors.fill: parent

            focus: false

            color: "#333"
            // the credit of the tiles loader's map is shown below, another plugin shows its own
            copyrightsVisible: !control.ownMap || !tiles

            Component.onCompleted: {
                // assign plugin after map is created

                // collect available map plugins: ours is "default", the rest are third party
                var probe = Qt.createQmlObject(`import QtLocation 5.12; Plugin {}`, mapView)
                var names = []
                for(var i in probe.availableServiceProviders){
                    var n = probe.availableServiceProviders[i]
                    if(n !== "default") names.push(n)
                }
                probe.destroy()
                control.mapPlugins = names

                // tiles are drawn by the tiles loader plugin, or by the map plugin the settings name
                var provider = mapPlugin.prefs.provider.text.trim()
                control.mapPluginName = names.indexOf(provider) >= 0 ? provider : "default"

                var plugin = Qt.createQmlObject(`
                    import QtLocation 5.12
                    Plugin {
                        preferred: [
                            control.mapPluginName,
                            "default",
                            "osm"
                        ]
                    }
                `, mapView)

                mapView.plugin=plugin

                control.updateTiles()
            }

            activeMapType: {
                // ours: the map the settings are resolved to, by its name
                // third party: the map type of the settings, by its description
                var own = control.ownMap && tiles
                var v = own ? tiles.mapId : mapPlugin.prefs.maptype.text
                for(var i in mapView.supportedMapTypes){
                    var mt=mapView.supportedMapTypes[i]
                    if((own ? mt.name : mt.description) !== v) continue
                    return mt
                }
                return mapView.supportedMapTypes[0]
            }



            Loader {
                active: showFleet
                // asynchronous: true
                sourceComponent: FleetMapItems { }
            }
            Loader {
                active: showMission
                // asynchronous: true
                sourceComponent: MissionMapItems { }
            }
            Loader {
                active: showNavigation
                // asynchronous: true
                sourceComponent: NavigationMapItems { }
            }

            Connections {
                enabled: showFleet && showNavigation
                target: apx.fleet.current.mission
                function onTriggered(){ mapView.showRegion(apx.fleet.current.mission.boundingGeoRectangle()) }
            }
        }

    }

    // credit of the map drawn: its provider's terms ask for it, always on the map
    Rectangle {
        id: credits
        z: 100
        readonly property string attribution: (tiles && ownMap) ? tiles.mapAttribution : ""
        readonly property string notice: {
            // the map is drawn by the plugin it was created with
            if(mapPluginWanted !== mapPluginName)
                return qsTr("Restart the application to apply the tiles provider")
            return (tiles && ownMap) ? tiles.mapNotice : ""
        }

        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: creditsText.width + Style.spacing*2
        height: creditsText.height + Style.spacing
        visible: creditsText.text !== ""
        color: "#A0000000"
        radius: Style.spacing

        Text {
            id: creditsText
            anchors.centerIn: parent
            // two lines on a narrow map, the bottom bar keeps its place
            width: Math.min(implicitWidth, control.width*0.45)
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignRight
            textFormat: Text.StyledText
            font: apx.font_narrow(Style.fontSize*0.7)
            color: "#fff"
            linkColor: "#9cf"
            text: {
                var lines = []
                // why no tiles are drawn: a key not set, a server that refused
                if(credits.notice) lines.push("<font color='#fc6'>" + credits.notice + "</font>")
                if(credits.attribution) lines.push(credits.attribution)
                return lines.join("<br>")
            }
            onLinkActivated: (link) => Qt.openUrlExternally(link)
        }
    }
}
