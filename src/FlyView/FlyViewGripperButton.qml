import QGroundControl
import QGroundControl.FlyView

ToolStripAction {
    id:         action
    objectName: "flyToolStrip_gripperButton"
    text:       qsTr("Gripper")
    iconSource: "/res/Gripper.svg"
    visible:    _gripperAvailable && QGroundControl.settingsManager.flyViewSettings.showGripperButton.rawValue

    property var   _activeVehicle:      QGroundControl.multiVehicleManager.activeVehicle
    property bool  _gripperAvailable:   _activeVehicle ? _activeVehicle.hasGripper : false

    dropPanelComponent: Component {
        FlyViewGripperDropPanel {
        }
    }
}
