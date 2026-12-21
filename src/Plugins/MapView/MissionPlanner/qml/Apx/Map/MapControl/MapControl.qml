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

    // height of the credit strip at the bottom, for the controls to stand on it: they are
    // translucent, the strip is seen behind a part of them otherwise.
    // The padding of the control is not for that: the main layout sets it
    readonly property real creditsHeight: credits.visible ? credits.height : 0

    //internal
    property var mapPlugin: apx.tools.missionplanner

    // tiles loader: resolves the map settings to a map there is, says its credit
    readonly property var tiles: (apx.tools && apx.tools.location) ? apx.tools.location : null

    // map settings are given to the tiles loader as they are changed
    readonly property string tilesSettings: [
        mapPlugin.prefs.provider.text,
        mapPlugin.prefs.maptype.text
    ].join("\n")
    // not from the handler itself: the settings are written there, a binding loop
    onTilesSettingsChanged: Qt.callLater(updateTiles)

    function updateTiles()
    {
        if(!tiles) return
        var prefs = mapPlugin.prefs
        tiles.setMap(prefs.provider.text, prefs.maptype.text)

        // what there is to choose of
        prefs.provider.enumStrings = tiles.mapProviders
        prefs.maptype.enumStrings = tiles.mapTypes

        // A provider chosen may be not there now: its plugin waits for an update, the drive with
        // its file is not connected. The default map is drawn then, and the choice is left as it
        // is: it is drawn again as soon as the provider is back, see onMapsChanged
        if(prefs.provider.text !== tiles.mapProvider) return

        // a map type the provider has not is replaced with the one drawn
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
            // the credit of the map is shown below, as its provider says it
            copyrightsVisible: false

            Component.onCompleted: {
                // assign plugin after map is created
                // tiles of every provider are drawn by the tiles loader plugin
                var plugin = Qt.createQmlObject(`
                    import QtLocation 5.12
                    Plugin {
                        name: "default"
                    }
                `, mapView)

                mapView.plugin=plugin

                control.updateTiles()
            }

            activeMapType: {
                // the map the settings are resolved to, by its name
                var v = tiles ? tiles.mapId : ""
                for(var i in mapView.supportedMapTypes){
                    var mt=mapView.supportedMapTypes[i]
                    if(mt.name !== v) continue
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

    // credit of the map drawn: its provider's terms ask for it, always on the map.
    // A part of the map, not of the controls: a strip over the map (the background, z is -1)
    // and under everything else
    Rectangle {
        id: credits
        z: -0.5
        readonly property string attribution: tiles ? tiles.mapAttribution : ""
        readonly property string notice: tiles ? tiles.mapNotice : ""

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: creditsText.height + 2
        visible: creditsText.text !== ""
        color: "#80000000"

        Text {
            id: creditsText
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: Style.spacing
            anchors.rightMargin: Style.spacing
            anchors.bottomMargin: 1
            // more lines on a narrow map: the credit is to be shown in full
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignRight
            textFormat: Text.StyledText
            // as the text of the map scale
            font: apx.font_narrow(Style.buttonSize*0.38)
            color: "#fff"
            linkColor: "#9cf"
            text: {
                var parts = []
                // why no tiles are drawn: a key not set, a server that refused
                if(credits.notice) parts.push("<font color='#fc6'>" + credits.notice + "</font>")
                if(credits.attribution) parts.push(credits.attribution)
                return parts.join(" · ")
            }
            onLinkActivated: (link) => Qt.openUrlExternally(link)
        }
    }
}
