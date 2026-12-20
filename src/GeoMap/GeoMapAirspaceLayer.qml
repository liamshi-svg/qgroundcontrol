pragma ComponentBehavior: Bound

import QtQuick

import QGroundControl
import QGroundControl.Controls
import QGroundControl.GeoMap

Item {
    id: root

    required property var mapView
    readonly property var _monitor: mainWindow.civilAirspaceMonitor
    readonly property var _options: AccessController.airspaceOptions
    anchors.fill: parent
    visible: mainWindow.civilAirspaceEnabled && _options.map

    AirspaceMapModel {
        id: viewport
        anchors.fill: parent
        monitor: mainWindow.civilAirspaceMonitor
        center: root.mapView.camera.center
        zoomLevel: root.mapView.zoomLevel
        projection: [center, root.mapView.camera.distance, root.mapView.camera.heading, root.mapView.camera.tilt]
        coordinateAt: function(point) {
            const coordinate = root.mapView.surfaceCoordinateAt(point)
            return coordinate.isValid ? coordinate : root.mapView.camera.coordinateAtScreenPoint(point)
        }
    }

    Repeater {
        model: viewport.polygons

        delegate: GeoMapDrapedArea {
            required property var modelData
            scene: root.mapView.scene
            surfaceModel: root.mapView.surfaceModel
            coordinates: modelData.outer
            holes: modelData.holes
            fillColor: Qt.rgba(1, 0, 0, root._options.redPercent / 100)
        }
    }

    Repeater {
        model: viewport.yellowLines

        delegate: GeoMapPolyline {
            required property var modelData
            scene: root.mapView.scene
            surfaceModel: root.mapView.surfaceModel
            coordinates: modelData
            strokeColor: "#ffff00"
            strokeWidth: 2
        }
    }

    QGCLabel {
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: ScreenTools.defaultFontPixelHeight
        visible: root._monitor.datasetDate !== "" && viewport.limited
        text: qsTr("Some civil airspace boundaries are hidden at this scale. Zoom in to see details.")
        color: "white"
        style: Text.Outline
        styleColor: "black"
    }
}
