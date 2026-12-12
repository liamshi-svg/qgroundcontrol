import QtQuick
import QtQuick.Controls

import QGroundControl
import QGroundControl.Controls

// Important Note: Toolbar buttons must manage their checked state manually in order to support
// view switch prevention. This means they can't be checkable or autoExclusive.

Button {
    id:                 button
    height:             ScreenTools.defaultFontPixelHeight * 3
    leftPadding:        _horizontalMargin
    rightPadding:       _horizontalMargin
    checkable:          false

    property bool logo: false

    property real _horizontalMargin: ScreenTools.defaultFontPixelWidth

    onCheckedChanged: checkable = false

    background: Rectangle {
        anchors.fill:   parent
        color:          button.checked ? qgcPal.accent : Qt.rgba(0,0,0,0)
        border.color:   "red"
        border.width:   QGroundControl.corePlugin.showTouchAreas ? 3 : 0
    }

    contentItem: Row {
        spacing:                ScreenTools.defaultFontPixelWidth
        anchors.verticalCenter: button.verticalCenter
        // Logo buttons use Image so they support raster and vector sources; non-logo buttons
        // tint their monochrome icon through QGCColoredImage. Plain `Row` skips visible:false items.
        Loader {
            active:                 button.logo && button.icon.source.toString().length > 0
            visible:                button.logo
            height:                 ScreenTools.defaultFontPixelHeight * 2
            width:                  height
            anchors.verticalCenter: parent.verticalCenter
            sourceComponent: Component {
                Image {
                    source: button.icon.source
                    fillMode: Image.PreserveAspectFit
                    mipmap: true
                    antialiasing: true

                    Rectangle {
                        objectName:         "toolbar_qgcUpdateAvailableBadge"
                        anchors.top:        parent.top
                        anchors.right:      parent.right
                        anchors.topMargin:  -height * 0.25
                        anchors.rightMargin: -width * 0.25
                        width:              ScreenTools.defaultFontPixelHeight
                        height:             width
                        radius:             width / 2
                        color:              Qt.rgba(1, 1, 1, 0.75)
                        visible:            QGroundControl.newStableVersion !== ""

                        QGCColoredImage {
                            anchors.fill:   parent
                            source:         "/res/UpdateAvailable.svg"
                            color:          qgcPal.colorBlue
                        }
                    }
                }
            }
        }
        QGCColoredImage {
            visible:                !button.logo
            height:                 ScreenTools.defaultFontPixelHeight * 2
            width:                  height
            sourceSize.height:      parent.height
            fillMode:               Image.PreserveAspectFit
            color:                  button.checked ? qgcPal.accentText : qgcPal.textPrimary
            source:                 visible ? button.icon.source : ""
            anchors.verticalCenter: parent.verticalCenter
        }
        Label {
            id:                     _label
            visible:                text !== ""
            text:                   button.text
            color:                  button.checked ? qgcPal.accentText : qgcPal.textPrimary
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
