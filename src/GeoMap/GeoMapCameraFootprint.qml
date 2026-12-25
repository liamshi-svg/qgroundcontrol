import QtQuick
import QtQuick.Shapes
import QtPositioning

import QGroundControl
import QGroundControl.Controls
import QGroundControl.GeoMap

/// The ground the active gimbal's camera sees: a patch below the vehicle while it looks down, reaching out in front of
/// it as it looks up. Takes the ground for level, at its height below the vehicle, and nothing on it for in the way.
Item {
    id: root

    property var scene
    property var surfaceModel
    property var vehicle
    property var position: QtPositioning.coordinate()   ///< Where the vehicle is drawn
    property real homeTerrainBias: 0                    ///< See GeoMapVehicleItem

    /// There is ground to show: the camera doesn't look above the horizon and the vehicle is in the air
    readonly property bool available: _footprint.length > 0

    readonly property var _settings: QGroundControl.settingsManager.gimbalControllerSettings
    readonly property var _gimbal: vehicle ? vehicle.gimbalController.activeGimbal : null
    readonly property size _videoSize: QGroundControl.videoManager.primaryStream.videoSize
    readonly property real _horizontalFov: _settings.cameraHFov.rawValue
    // Of the picture's shape rather than from its setting, which stays when the camera doesn't report it
    readonly property real _verticalFov: _videoSize.width > 0 && _videoSize.height > 0
        ? 2 * Math.atan(Math.tan(_horizontalFov * Math.PI / 360) * _videoSize.height / _videoSize.width) * 180 / Math.PI
        : _settings.cameraVFov.rawValue
    // terrainDataHeightAt does not notify: bumped as terrain tiles arrive
    property int _terrainRevision: 0
    readonly property real _height: {
        _terrainRevision
        return surfaceModel && position.isValid
            ? position.altitude + homeTerrainBias - surfaceModel.terrainDataHeightAt(position) : 0
    }
    readonly property var _footprint: _gimbal && _settings.showAzimuthIndicatorOnMap.rawValue
        ? footprintPath.footprintCoordinates(position, _gimbal.absoluteYaw.rawValue, _gimbal.absolutePitch.rawValue,
                                             _height, _horizontalFov, _verticalFov)
        : []
    // The camera's near plane cuts the lines of a footprint that reaches behind it. Their ends, joined in order, are
    // the part before the plane: a footprint is convex.
    readonly property var _screenRing: footprintPath.screenLines.length > 0
        ? Array.prototype.concat.apply([], footprintPath.screenLines.map(line => Array.from(line))) : []

    GeoMapProjectedPath {
        id: footprintPath
        scene: root.scene
        surfaceModel: root.surfaceModel
        // Skip the projection work entirely while hidden
        coordinates: root.visible ? root._footprint : []
    }

    // The middles of the nearest and the furthest edge, which the filling fades between
    GeoMapProjectedPath {
        id: fadePath

        readonly property bool complete: screenPoints.length === 2

        scene: root.scene
        surfaceModel: root.surfaceModel
        coordinates: footprintPath.coordinates.length === 17
            ? [footprintPath.coordinates[14], footprintPath.coordinates[6]] : []
    }

    QGCPalette { id: qgcPal }

    // Light lines, which show on satellite pictures
    QGCMapPalette {
        id: mapPal
        lightColors: true
    }

    Shape {
        objectName: "geoMapCameraFootprint"
        visible: root._screenRing.length > 2

        ShapePath {
            strokeColor: Qt.alpha(mapPal.text, 0.7)
            strokeWidth: 1.5
            fillColor: Qt.alpha(qgcPal.brandPrimary, 0.25)
            fillGradient: fadePath.complete ? fade : null
            PathPolyline { path: root._screenRing.concat(root._screenRing.slice(0, 1)) }
        }
    }

    LinearGradient {
        id: fade
        x1: fadePath.complete ? fadePath.screenPoints[0].x : 0
        y1: fadePath.complete ? fadePath.screenPoints[0].y : 0
        x2: fadePath.complete ? fadePath.screenPoints[1].x : 0
        y2: fadePath.complete ? fadePath.screenPoints[1].y : 0

        GradientStop { position: 0; color: Qt.alpha(qgcPal.brandPrimary, 0.4) }
        GradientStop { position: 1; color: Qt.alpha(qgcPal.brandPrimary, 0.12) }
    }

    Connections {
        target: root.surfaceModel

        function onTerrainDataChanged() {
            root._terrainRevision++
        }
    }
}
