import QtQuick

import QGroundControl
import QGroundControl.Controls

/// The gripper actions beside the camera column, opened by its last button.
Rectangle {
    id: root
    objectName: "flyViewGripperPanel"

    required property real buttonSize

    signal actionSent()

    width: visible ? actions.width + ScreenTools.defaultFontPixelWidth * 2 : 0
    height: actions.height + ScreenTools.defaultFontPixelWidth * 2
    radius: ScreenTools.defaultBorderRadius
    color: Qt.alpha(qgcPal.window, 0.88)

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    // The actions shared with the tool strip close the drop panel they are in
    QtObject {
        id: dropPanel

        function hide() {
            root.actionSent()
        }
    }

    DeadMouseArea {
        anchors.fill: parent
    }

    FlyViewGripperDropPanel {
        id: actions
        anchors.centerIn: parent
        minimumButtonHeight: root.buttonSize
    }
}
