/****************************************************************************
 *
 * (c) 2009-2024 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

import QtQuick
import QtQuick3D
import QtPositioning

import QGroundControl
import QGroundControl.Controls
import QGroundControl.GeoMap

/// Vehicle marker for the GeoMap: 2D top-down icon that crossfades into a
/// paper-airplane 3D model (heading/roll/pitch attitude) during the 2D<->3D
/// terrain-scale transition. Anchored at true AMSL altitude, bias-corrected
/// by the DEM-vs-home-AMSL offset so a landed vehicle sits exactly on the
/// rendered mesh despite DEM/GPS disagreement.
GeoMapItem {
    id: root

    property var vehicle
    property var position: vehicle ? vehicle.coordinate : QtPositioning.coordinate() ///< Where the vehicle is drawn
    property real size: ScreenTools.defaultFontPixelHeight * 3
    property bool showsViewDirection: true ///< False while the ground the active gimbal's camera sees is drawn
    /// How much larger than its usual size the 3D model is drawn: it grows as the camera comes close
    readonly property real closeUp: cameraDepth > 0 ? Math.max(1, Math.min(4, 150 / cameraDepth)) : 1

    width: size
    height: size
    anchorPoint: Qt.point(width / 2, height / 2)
    altitudeMode: GeoMapItem.Absolute
    // position.altitude (GLOBAL_POSITION_INT), not the altitudeAMSL fact:
    // on PX4 the fact switches to the baro-frame ALTITUDE message, which
    // disagrees with the GPS frame used by the trajectory and HOME_POSITION
    coordinate: QtPositioning.coordinate(position.latitude, position.longitude, position.altitude + _homeTerrainBias)
    visible: position.isValid

    readonly property var _activeVehicle: QGroundControl.multiVehicleManager.activeVehicle
    readonly property real _dimming: vehicle && vehicle === _activeVehicle ? 1.0 : 0.5
    readonly property real _heading: vehicle && !isNaN(vehicle.heading.value) ? vehicle.heading.value : 0
    readonly property real _roll: vehicle && !isNaN(vehicle.roll.value) ? vehicle.roll.value : 0
    readonly property real _pitch: vehicle && !isNaN(vehicle.pitch.value) ? vehicle.pitch.value : 0
    readonly property var _camera: scene ? scene.camera : null
    readonly property real _cameraHeading: _camera ? _camera.heading : 0
    readonly property real _cameraTilt: _camera ? _camera.tilt : 0
    readonly property bool _multiVehicle: QGroundControl.multiVehicleManager.vehicles.count > 1
    readonly property bool _showGimbalAzimuth: QGroundControl.settingsManager.gimbalControllerSettings.showAzimuthIndicatorOnMap.rawValue

    // DEM height minus vehicle-reported AMSL, sampled at home. terrainHeightAt
    // is not a binding dependency, so re-sampled explicitly below as terrain
    // tiles arrive and when home moves.
    property real _homeTerrainBias: 0

    function _updateHomeTerrainBias() {
        if (surfaceModel && vehicle && vehicle.homePosition.isValid && !isNaN(vehicle.homePosition.altitude)) {
            _homeTerrainBias = surfaceModel.terrainDataHeightAt(vehicle.homePosition) - vehicle.homePosition.altitude
        } else {
            _homeTerrainBias = 0
        }
    }

    onVehicleChanged: _updateHomeTerrainBias()
    onSurfaceModelChanged: _updateHomeTerrainBias()

    // Constant apparent size but for closeUp: scene units per screen pixel at the vehicle.
    // Built-in QtQuick3D meshes are 100 units across.
    readonly property real _modelScale: cameraDepth > 0
        ? root.size * closeUp * cameraDepth * _camera.unitsPerPixelAtUnitDistance / 100
        : 1
    // Part of the way to the camera the model is moved, and made smaller by. It looks the same from there, but the
    // markers around the vehicle don't cover it
    readonly property real _raise: 0.3

    // Where the camera of each gimbal looks. In screen space in 3D too, foreshortened as the ground is
    Repeater {
        model: root.vehicle ? root.vehicle.gimbalController.gimbals : []

        GimbalViewFan {
            objectName: "geoMapVehicleGimbalAzimuth"
            anchors.centerIn: parent
            width: root.size * 4
            height: width
            // Camera heading rotates map north on screen; the fan follows
            rotation: gimbalYaw + root._cameraHeading
            // The 3D model it surrounds grows
            scale: 1 + ((Math.min(root.closeUp, 2) - 1) * (1 - root.contentOpacity2D))
            visible: !isNaN(gimbalYaw) && root._showGimbalAzimuth && (root.showsViewDirection || !_active)
            opacity: root._dimming * (_active ? 1.0 : 0.4)

            readonly property real gimbalYaw: object.absoluteYaw.rawValue
            readonly property bool _active: !!root.vehicle && object === root.vehicle.gimbalController.activeGimbal

            transform: Scale {
                origin.x: root.size * 2
                origin.y: root.size * 2
                yScale: Math.max(0.3, Math.cos(root._cameraTilt * Math.PI / 180))
            }
        }
    }

    Image {
        id: vehicleIcon

        anchors.fill: parent
        source: root.vehicle ? root.vehicle.vehicleImageOpaque : ""
        mipmap: true
        sourceSize.width: root.size
        fillMode: Image.PreserveAspectFit
        opacity: root.contentOpacity2D * root._dimming
        // Camera heading rotates map north on screen; the icon follows
        rotation: root._heading + root._cameraHeading
    }

    QGCLabel {
        objectName: "geoMapVehicleLabel"
        anchors.top: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        color: "white"
        style: Text.Outline
        styleColor: "black"
        font.bold: true
        font.pointSize: ScreenTools.smallFontPointSize
        visible: root._multiVehicle
        text: visible && root.vehicle ? qsTr("Vehicle %1").arg(root.vehicle.id) : ""
    }

    delegate3D: Component {
        // Paper-airplane dart matching the 2D icon. Scene axes are x east,
        // y north, z up; heading is CW from north while positive z-rotation
        // is CCW, hence the negation.
        Node {
            Node {
                readonly property real modelScale: root._modelScale * (1 - root._raise)

                position: root._camera ? root._camera.scenePosition.minus(root.scenePosition).times(root._raise)
                                       : Qt.vector3d(0, 0, 0)
                eulerRotation.z: -root._heading
                scale: Qt.vector3d(modelScale, modelScale, modelScale)

                Model {
                    eulerRotation.x: root._pitch
                    eulerRotation.y: root._roll
                    geometry: PaperPlaneGeometry {}
                    opacity: root._dimming

                    materials: PrincipledMaterial {
                        vertexColorsEnabled: true
                        cullMode: Material.NoCulling
                    }
                }
            }
        }
    }

    Connections {
        target: root.surfaceModel

        function onTerrainDataChanged() {
            root._updateHomeTerrainBias()
        }
    }

    Connections {
        target: root.vehicle

        function onHomePositionChanged() {
            root._updateHomeTerrainBias()
        }
    }
}
