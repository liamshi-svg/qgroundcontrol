import QtQuick
import QtQuick.Controls

import QGroundControl
import QGroundControl.Controls

/// Pop-up with a text about the civil airspace and one button.
Dialog {
    id: root

    required property string actionText
    property int actionRole: DialogButtonBox.RejectRole
    property alias text: label.text

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent.width * 0.9, ScreenTools.defaultFontPixelWidth * 72)
    height: Math.min(parent.height * 0.75, ScreenTools.defaultFontPixelHeight * 20)
    modal: true
    onAboutToShow: mainWindow.dismissMapClickPanel()

    background: Rectangle {
        color: QGroundControl.globalPalette.window
        border.color: QGroundControl.globalPalette.borderSubtle
        radius: ScreenTools.defaultBorderRadius
    }

    header: QGCLabel {
        padding: root.padding
        text: root.title
        font.pointSize: ScreenTools.mediumFontPointSize
        wrapMode: Text.Wrap
    }

    footer: DialogButtonBox {
        background: null
        padding: root.padding
        alignment: Qt.AlignRight

        QGCButton {
            objectName: "airspaceDialogButton"
            text: root.actionText
            primary: root.actionRole === DialogButtonBox.AcceptRole
            DialogButtonBox.buttonRole: root.actionRole
        }
    }

    contentItem: ScrollView {
        contentWidth: availableWidth

        QGCLabel {
            id: label
            width: root.availableWidth
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
    }
}
