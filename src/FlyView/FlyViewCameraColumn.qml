import QtQuick

import QGroundControl
import QGroundControl.Controls

/// Zoom, record and photo at the thumb. The last button opens the full camera panel and the gripper.
Rectangle {
    id: root

    required property real buttonSize
    /// Zoom leaves first when there is less room; the full panel has it too
    required property real maximumHeight
    /// The camera buttons belong to the video; the gripper is there over the map too
    property bool cameraControls: true
    property bool expanded: false

    readonly property var _vehicle: QGroundControl.multiVehicleManager.activeVehicle
    readonly property var _cameraManager: _vehicle ? _vehicle.cameraManager : null
    readonly property var _camera: _cameraManager && cameraControls ? _cameraManager.currentCameraInstance : null
    readonly property bool hasGripper: !!_vehicle && _vehicle.hasGripper &&
                                       QGroundControl.settingsManager.flyViewSettings.showGripperButton.rawValue
    readonly property bool available: hasGripper || (!!_camera && (_camera.capturesVideo || _camera.capturesPhotos ||
                                                                   _camera.hasTracking || _camera.hasVideoStream))
    readonly property bool _photoMode: !!_camera && (_camera.cameraMode === MavlinkCameraControlInterface.CAM_MODE_PHOTO ||
                                                     _camera.cameraMode === MavlinkCameraControlInterface.CAM_MODE_SURVEY)
    readonly property bool _showRecord: !!_camera && (_camera.hasModes ? !_photoMode : _camera.capturesVideo)
    readonly property bool _showPhoto: !!_camera && (_camera.hasModes ? _photoMode
                                                                      : _camera.hasVideoStream || _camera.capturesPhotos)
    readonly property bool _recording: !!_camera && _camera.captureVideoState === MavlinkCameraControlInterface.CaptureVideoStateCapturing
    readonly property bool _takingPhotos: !!_camera && _camera.capturePhotosState === MavlinkCameraControlInterface.CapturePhotosStateCapturingMultiplePhotos
    readonly property int _captureButtons: (_showRecord ? 1 : 0) + (_showPhoto ? 1 : 0) + 1
    readonly property bool _showZoom: !!_camera && _camera.hasZoom &&
                                      (_captureButtons + 2) * (buttonSize + column.spacing) + radius <= maximumHeight

    objectName: "flyViewCameraColumn"
    width: buttonSize + ScreenTools.defaultFontPixelWidth
    height: column.height + radius / 2
    radius: width / 2
    color: Qt.alpha(qgcPal.window, 0.88)

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    DeadMouseArea {
        anchors.fill: parent
    }

    Column {
        id: column
        anchors.centerIn: parent
        spacing: ScreenTools.defaultFontPixelHeight / 4

        QGCButton {
            objectName: "flyViewZoomInButton"
            width: root.buttonSize
            height: root.buttonSize
            backRadius: height / 2
            showBorder: false
            pointSize: ScreenTools.largeFontPointSize
            text: "+"
            visible: root._showZoom
            onClicked: root._camera.stepZoom(1)
        }

        QGCButton {
            objectName: "flyViewZoomOutButton"
            width: root.buttonSize
            height: root.buttonSize
            backRadius: height / 2
            showBorder: false
            pointSize: ScreenTools.largeFontPointSize
            text: "−"
            visible: root._showZoom
            onClicked: root._camera.stepZoom(-1)
        }

        Rectangle {
            objectName: "flyViewRecordButton"
            width: root.buttonSize
            height: root.buttonSize
            radius: height / 2
            color: "transparent"
            border.color: qgcPal.textPrimary
            border.width: Math.max(2, width * 0.05)
            visible: root._showRecord
            enabled: !!root._camera && root._camera.captureVideoState !== MavlinkCameraControlInterface.CaptureVideoStateDisabled
            opacity: enabled ? 1 : 0.4

            Rectangle {
                anchors.centerIn: parent
                width: parent.width * (root._recording ? 0.4 : 0.72)
                height: width
                radius: root._recording ? width * 0.15 : width / 2
                color: qgcPal.videoCaptureButtonColor
            }

            MouseArea {
                anchors.fill: parent
                onClicked: root._camera.toggleVideoRecording()
            }
        }

        QGCLabel {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root._camera ? root._camera.recordTimeStr : ""
            font.pointSize: ScreenTools.smallFontPointSize
            visible: root._showRecord && root._recording
        }

        QGCButton {
            objectName: "flyViewPhotoButton"
            width: root.buttonSize
            height: root.buttonSize
            backRadius: height / 2
            showBorder: false
            leftPadding: 0
            rightPadding: 0
            text: root._takingPhotos ? qsTr("Stop") : qsTr("Photo")
            visible: root._showPhoto
            enabled: !!root._camera && root._camera.capturePhotosState !== MavlinkCameraControlInterface.CapturePhotosStateDisabled
            onClicked: {
                if (root._takingPhotos) {
                    root._camera.stopTakePhoto()
                } else if (root._camera.capturePhotosState === MavlinkCameraControlInterface.CapturePhotosStateIdle) {
                    root._camera.takePhoto()
                }
            }
        }

        QGCButton {
            objectName: "flyViewCameraMoreButton"
            width: root.buttonSize
            height: root.buttonSize
            backRadius: height / 2
            showBorder: false
            leftPadding: 0
            rightPadding: 0
            text: root.expanded ? qsTr("Close") : qsTr("More")
            onClicked: root.expanded = !root.expanded
        }
    }
}
