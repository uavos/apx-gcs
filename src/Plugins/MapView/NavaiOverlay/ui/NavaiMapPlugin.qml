import QtQuick
import QtPositioning
import QtLocation

import Apx.Application
import Apx.Navai 1.0

AppPlugin {
    id: plugin

    sourceComponent: Component {
        Item {
            id: navaiLayer

            objectName: "NavaiResultsOverlay"

            property var baseMap: ui.map
            property var navai: apx.tools.navai
            property int mapRevision: 0
            property bool navaiAvailable: navai !== null && navai !== undefined
            property bool navaiActive: navaiAvailable && navai.active

            anchors.fill: parent
            visible: navaiAvailable && navaiActive
            z: 100000

            Component.onCompleted: {
                console.log("NavaiMapPlugin loaded", navaiLayer.navai)
            }

            Connections {
                target: navaiLayer.baseMap
                ignoreUnknownSignals: true

                function onCenterChanged() {
                    navaiLayer.mapRevision++
                }

                function onZoomLevelChanged() {
                    navaiLayer.mapRevision++
                }

                function onBearingChanged() {
                    navaiLayer.mapRevision++
                }

                function onTiltChanged() {
                    navaiLayer.mapRevision++
                }

                function onWidthChanged() {
                    navaiLayer.mapRevision++
                }

                function onHeightChanged() {
                    navaiLayer.mapRevision++
                }
            }

            // The zone of a map to build on board, drawn from Tools > Navai >
            // Map download.
            Loader {
                active: navaiLayer.navaiAvailable && !!navaiLayer.baseMap
                sourceComponent: Component {
                    NavaiMapZone {
                        plan: navaiLayer.navai.mapPlan
                    }
                }
                onLoaded: {
                    item.parent = navaiLayer.baseMap
                    navaiLayer.baseMap.addMapItemGroup(item)
                }
            }

            // The tiles of the planned map inside the zone; zoom in to see
            // what one frame covers.
            Loader {
                active: navaiLayer.navaiAvailable && !!navaiLayer.baseMap
                sourceComponent: Component {
                    NavaiZoneGrid {
                        plan: navaiLayer.navai.mapPlan
                        center: navaiLayer.baseMap.center
                        zoomLevel: navaiLayer.baseMap.zoomLevel
                        bearing: navaiLayer.baseMap.bearing
                        pointer: navaiLayer.baseMap.mouseCoordinate
                    }
                }
                onLoaded: {
                    item.parent = navaiLayer.baseMap
                    item.anchors.fill = navaiLayer.baseMap
                }
            }

            // The map download of the board, from the autopilot telemetry
            // (est.usr.u1): shown at the top of the map while it runs.
            Rectangle {
                id: downloadBar

                readonly property int percent: navaiLayer.navaiAvailable
                    ? navaiLayer.navai.mapPlan.downloadPercent
                    : 0

                visible: percent > 0
                anchors.top: parent.top
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.topMargin: 8
                width: 260
                height: 22
                radius: 3
                z: 100001
                color: Qt.rgba(0.0, 0.08, 0.30, 0.8)
                border.color: "#2962FF"
                border.width: 1

                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.margins: 2
                    width: (parent.width - 4) * downloadBar.percent / 100
                    radius: 2
                    color: "#2962FF"
                }

                Text {
                    anchors.centerIn: parent
                    text: qsTr("NAVAI map download: %1%").arg(downloadBar.percent)
                    color: "white"
                    font.pixelSize: 11
                }
            }

            // The positions NAVAI recognized, from the telemetry of the
            // autopilot (est.cam.lat/lon, est.usr.u3 and u5).
            Repeater {
                model: navaiLayer.navaiActive
                    ? navaiLayer.navai.resultsModel
                    : 0

                delegate: Item {
                    id: resultItem

                    required property real latitude
                    required property real longitude
                    required property real percent
                    required property real radiusMeters
                    required property string label
                    required property real itemOpacity
                    required property bool latest

                    property var attachedMap: null
                    // Only the latest result is drawn in full: its label, its
                    // error circle. The earlier ones stay
                    // on the map as small half transparent dots, so a long
                    // flight does not bury the map under labels.
                    property bool detailsVisible: latest

                    function attachToMap()
                    {
                        if (attachedMap === navaiLayer.baseMap)
                            return

                        if (attachedMap) {
                            attachedMap.removeMapItem(errorCircle)
                        }

                        attachedMap = navaiLayer.baseMap

                        if (attachedMap) {
                            attachedMap.addMapItem(errorCircle)
                        }
                    }

                    Component.onCompleted: attachToMap()
                    Component.onDestruction: {
                        if (attachedMap) {
                            attachedMap.removeMapItem(errorCircle)
                        }
                    }

                    // Error radius of the position: the aircraft is inside this circle.
                    MapCircle {
                        id: errorCircle

                        visible: resultItem.latest && resultItem.validCoordinate &&
                                 resultItem.radiusMeters > 0
                        opacity: resultItem.itemOpacity
                        z: 99995
                        center: resultItem.centerCoord
                        radius: resultItem.radiusMeters
                        color: Qt.rgba(0.0, 0.55, 1.0, 0.20)
                        border.color: Qt.rgba(0.0, 0.55, 1.0, 0.9)
                        border.width: 1
                    }

                    Connections {
                        target: navaiLayer

                        function onBaseMapChanged() {
                            Qt.callLater(resultItem.attachToMap)
                        }
                    }

                    property bool validCoordinate:
                        isFinite(latitude) &&
                        isFinite(longitude) &&
                        latitude >= -90 &&
                        latitude <= 90 &&
                        longitude >= -180 &&
                        longitude <= 180

                    property var centerCoord: validCoordinate
                        ? QtPositioning.coordinate(latitude, longitude)
                        : QtPositioning.coordinate(0, 0)

                    property var centerPoint: {
                        navaiLayer.mapRevision

                        if (!validCoordinate || !navaiLayer.baseMap)
                            return Qt.point(0, 0)

                        var p = navaiLayer.baseMap.fromCoordinate(
                            centerCoord,
                            false
                        )

                        if (!p)
                            return Qt.point(0, 0)

                        return p
                    }

                    x: 0
                    y: 0
                    width: navaiLayer.width
                    height: navaiLayer.height

                    opacity: itemOpacity
                    visible: validCoordinate && itemOpacity > 0.01

                    z: 100000

                    Rectangle {
                        id: centerDot

                        width: resultItem.detailsVisible ? 10 : 6
                        height: width
                        radius: width / 2

                        x: resultItem.centerPoint.x - width / 2
                        y: resultItem.centerPoint.y - height / 2

                        color: resultItem.detailsVisible
                            ? Qt.rgba(0.0, 0.65, 1.0, 1.0)
                            : Qt.rgba(0.0, 0.40, 0.85, 0.75)
                        border.color: resultItem.detailsVisible
                            ? "white"
                            : "#168cff"
                        border.width: resultItem.detailsVisible ? 2 : 1
                        z: 2
                    }

                    Rectangle {
                        id: labelBox

                        visible: resultItem.detailsVisible

                        x: resultItem.centerPoint.x - width / 2
                        y: resultItem.centerPoint.y - height - 12

                        width: labelText.implicitWidth + 8
                        height: labelText.implicitHeight + 4

                        radius: 3

                        color: Qt.rgba(0.0, 0.08, 0.30, 0.75)

                        border.color: Qt.rgba(0.0, 0.55, 1.0, 0.8)
                        border.width: 1
                        z: 3

                        Text {
                            id: labelText

                            anchors.centerIn: parent

                            text: resultItem.label
                            color: "white"

                            font.pixelSize: 10
                        }
                    }
                }
            }
        }
    }

    uiComponent: "map"

    onLoaded: updateMap()

    function updateMap()
    {
        if (!ui.map || !plugin.item)
            return

        plugin.item.parent = ui.map
        plugin.item.anchors.fill = ui.map
        plugin.item.z = 100000
    }

    Connections {
        target: application

        function onUiComponentLoaded(name, object) {
            updateMap()
        }
    }
}
