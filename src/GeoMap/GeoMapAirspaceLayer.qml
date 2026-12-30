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
            required property string key
            readonly property var _polygon: root._monitor.mapPolygon(key)
            scene: root.mapView.scene
            surfaceModel: root.mapView.surfaceModel
            coordinates: _polygon.outer ?? []
            holes: _polygon.holes ?? []
            outlined: false
            fillColor: Qt.rgba(1, 0, 0, root._options.redPercent / 100)
        }
    }

    Repeater {
        model: viewport.yellowLines

        // Not a GeoMapPolyline: until its line is draped, that projects every vertex again as the camera moves
        delegate: GeoMapDrapedArea {
            required property string key
            scene: root.mapView.scene
            surfaceModel: root.mapView.surfaceModel
            closed: false
            coordinates: root._monitor.mapYellowLine(key)
            strokeColor: "#ffff00"
            strokeWidth: 2
        }
    }

    QGCLabel {
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: root.mapView.hintBottomMargin + ScreenTools.defaultFontPixelHeight
        visible: root._monitor.datasetDate !== "" && viewport.limited
        text: qsTr("Some civil airspace boundaries are hidden at this scale. Zoom in to see details.")
        color: "white"
        style: Text.Outline
        styleColor: "black"
    }
}
