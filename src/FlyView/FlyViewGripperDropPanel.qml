import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

ColumnLayout {
    spacing: ScreenTools.defaultFontHeight / 2

    property real minimumButtonHeight: 0
    property var _activeVehicle: QGroundControl.multiVehicleManager.activeVehicle
    property var _buttonTitles: [qsTr("Release"), qsTr("Grab"), qsTr("Hold")]
    property var _buttonActions: [MAVLinkEnums.GRIPPER_ACTION_RELEASE, MAVLinkEnums.GRIPPER_ACTION_GRAB, MAVLinkEnums.GRIPPER_ACTION_HOLD]

    Repeater {
        model: _buttonTitles

        QGCDelayButton {
            objectName:             "gripperAction_" + index
            Layout.fillWidth:       true
            Layout.preferredHeight: Math.max(implicitHeight, minimumButtonHeight)
            text:                   _buttonTitles[index]

            onActivated: {
                _activeVehicle.sendGripperAction(_buttonActions[index])
                dropPanel.hide()
            }
        }
    }
}
