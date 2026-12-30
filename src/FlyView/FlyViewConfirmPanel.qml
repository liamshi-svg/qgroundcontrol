import QtQuick

import QGroundControl
import QGroundControl.Controls

/// Tells what the guided action does and holds its confirmation, which the toolbar owns, near the thumbs.
Item {
    id: root

    required property var guidedController
    required property real buttonSize

    readonly property alias slot: confirmSlot
    readonly property var _confirm: guidedController ? guidedController.confirmDialog : null
    readonly property real _margins: ScreenTools.defaultFontPixelHeight / 2
    readonly property real _maxTextWidth: ScreenTools.defaultFontPixelWidth * 44
    readonly property real _textHeight: message.height + (warning.text !== "" ? warning.height : 0)

    width: Math.max(message.width, warning.width, confirmSlot.width) + (_margins * 2)
    height: _textHeight + confirmSlot.height + (_margins * 3)

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    Rectangle {
        objectName: "flyViewConfirmPanel"
        anchors.fill: parent
        radius: ScreenTools.defaultFontPixelHeight
        color: qgcPal.window
        border.color: qgcPal.borderSubtle
        border.width: 1
        visible: !!root._confirm && root._confirm.visible

        DeadMouseArea {
            anchors.fill: parent
        }

        QGCLabel {
            id: message
            y: root._margins
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(implicitWidth, root._maxTextWidth)
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            text: (root._confirm ? root._confirm.message + "\n" : "") + qsTr("Hold the button for 1 second to confirm")
        }

        QGCLabel {
            id: warning
            objectName: "flyViewConfirmWarning"
            anchors.top: message.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(implicitWidth, root._maxTextWidth)
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            text: root._confirm ? root._confirm.warning : ""
            color: qgcPal.warningText
            font.bold: true
            visible: text !== ""
        }
    }

    // Always visible: the confirmation can't become visible inside of something that waits for it
    Item {
        id: confirmSlot
        anchors.horizontalCenter: parent.horizontalCenter
        y: root._textHeight + (root._margins * 2)
        width: root._confirm ? root._confirm.width : 0
        height: root.buttonSize
    }
}
