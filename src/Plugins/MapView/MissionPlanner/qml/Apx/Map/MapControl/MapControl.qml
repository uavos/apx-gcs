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

        // what there is to choose of, and names of before replaced with what they are resolved to
        prefs.provider.enumStrings = tiles.mapProviders
        prefs.maptype.enumStrings = tiles.mapTypes
        if(prefs.provider.text !== tiles.mapProvider) prefs.provider.value = tiles.mapProvider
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

    // credit of the map drawn: its provider's terms ask for it, always on the map
    Rectangle {
        id: credits
        z: 100
        readonly property string attribution: tiles ? tiles.mapAttribution : ""
        readonly property string notice: tiles ? tiles.mapNotice : ""
        readonly property string logo: tiles ? tiles.mapLogo : ""
        // what there is to show, not what is shown: an item of a hidden one says it is not visible
        readonly property bool hasLogo: logo !== ""
        readonly property bool hasText: creditsText.text !== ""

        // the logo of a provider is as it is given: its height, and the room kept around it,
        // 10 at the sides and above and 5 below, are set by its terms
        readonly property real logoWidth: hasLogo ? creditsLogo.width + 20 : 0
        readonly property real logoHeight: hasLogo ? creditsLogo.height + 15 : 0
        readonly property real textHeight: hasText ? creditsText.height + Style.spacing : 0

        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: (hasLogo ? logoWidth : Style.spacing) + (hasText ? creditsText.width + Style.spacing : 0)
        height: Math.max(logoHeight, textHeight)
        visible: hasLogo || hasText
        color: "#A0000000"
        radius: Style.spacing

        Image {
            id: creditsLogo
            visible: credits.hasLogo
            x: 10
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 5
            height: 18
            width: implicitHeight > 0 ? Math.round(height*implicitWidth/implicitHeight) : 0
            // drawn of the vector picture at the size shown
            sourceSize.height: height
            source: credits.logo ? "../icons/" + credits.logo + ".svg" : ""
            Accessible.role: Accessible.Graphic
            Accessible.name: "Google Maps"
        }

        Text {
            id: creditsText
            anchors.right: parent.right
            anchors.rightMargin: Style.spacing
            // in line with the letters of the logo; lines taller than it are in the middle
            readonly property bool byLogo: credits.hasLogo && credits.textHeight <= credits.logoHeight
            anchors.verticalCenter: byLogo ? creditsLogo.verticalCenter : parent.verticalCenter
            anchors.verticalCenterOffset: byLogo ? -1 : 0
            // two lines on a narrow map, the bottom bar keeps its place
            width: Math.min(implicitWidth, control.width*0.45)
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignRight
            textFormat: Text.StyledText
            font: apx.font_narrow(Style.fontSize)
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
