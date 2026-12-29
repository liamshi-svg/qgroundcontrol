import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

/// Buttons over the Fly View video that tilt the active gimbal up or down by a fixed step per click.
ColumnLayout {
    id: root

    /// The owner clears this while the video is not the main view or something else needs the place
    property bool placed: true
    property bool wanted: QGroundControl.settingsManager.gimbalControllerSettings.showPitchButtons.rawValue
    /// Only the step buttons, when there is no room for the full set
    property bool compact: false
    property real minimumButtonSize: 0

    readonly property bool pressed: upButton.pressed || levelButton.pressed || downButton.pressed || straightDownButton.pressed
    readonly property real fullHeight: _buttonHeight * 4 + spacing * 3
    readonly property real compactHeight: _buttonHeight * 2 + spacing
    readonly property real _buttonHeight: Math.max(upButton.implicitHeight, minimumButtonSize)

    property var _activeVehicle:      QGroundControl.multiVehicleManager.activeVehicle
    property var _gimbalController:   _activeVehicle ? _activeVehicle.gimbalController : null
    property bool _gimbalAvailable:   !!_gimbalController && !!_gimbalController.activeGimbal

    readonly property real _stepDegrees: 5

    // The controller zeroes absolutePitch on every send and a gimbal without feedback never reports it back,
    // so the last pitch sent is the base for the next step.
    property real _targetPitch: 0

    function _setPitch(pitch) {
        _targetPitch = Math.max(-90, Math.min(30, pitch))
        _gimbalController.sendPitchBodyYaw(_targetPitch, 0)
    }

    function _stepPitch(direction) {
        const reportedPitch = _gimbalController.activeGimbal.absolutePitch.rawValue
        _setPitch((reportedPitch !== 0 ? reportedPitch : _targetPitch) + direction * _stepDegrees)
    }

    spacing: ScreenTools.defaultFontPixelHeight / 4
    visible: placed && wanted && _gimbalAvailable

    component PitchButton: QGCButton {
        Layout.fillWidth:       true
        Layout.preferredWidth:  Math.max(ScreenTools.defaultFontPixelHeight * 3, minimumButtonSize)
        Layout.preferredHeight: Math.max(implicitHeight, minimumButtonSize)
        backRadius:             minimumButtonSize > 0 ? height / 2 : ScreenTools.defaultBorderRadius

        property real minimumButtonSize: 0
    }

    PitchButton {
        id:         upButton
        objectName: "gimbalPitchUpButton"
        minimumButtonSize: root.minimumButtonSize
        text:       "▲"
        onClicked:  root._stepPitch(1)
    }

    PitchButton {
        id:         levelButton
        objectName: "gimbalPitchLevelButton"
        minimumButtonSize: root.minimumButtonSize
        text:       "0°"
        visible:    !root.compact
        onClicked:  root._setPitch(0)
    }

    PitchButton {
        id:         downButton
        objectName: "gimbalPitchDownButton"
        minimumButtonSize: root.minimumButtonSize
        text:       "▼"
        onClicked:  root._stepPitch(-1)
    }

    PitchButton {
        id:         straightDownButton
        objectName: "gimbalPitchStraightDownButton"
        minimumButtonSize: root.minimumButtonSize
        text:       "-90°"
        visible:    !root.compact
        onClicked:  root._setPitch(-90)
    }
}
