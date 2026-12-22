import QtQuick
import QtQuick.Shapes

import QGroundControl
import QGroundControl.Controls
import QGroundControl.Toolbar

/// Charge of the tablet or computer running the app, beside a picture of that device: a battery would look like the
/// vehicle's.
Item {
    id: root

    readonly property bool showIndicator: battery.available
    readonly property var _palette: QGroundControl.globalPalette
    readonly property bool _isTablet: ScreenTools.isMobile
    readonly property real _bezel: Math.max(2, Math.round(ScreenTools.defaultFontPixelHeight * 0.12))
    readonly property color _levelColor: battery.percent <= 15 ? _palette.errorIndicator
                                         : battery.percent <= 30 ? _palette.colorYellow
                                         : toolbarText.color

    implicitWidth: device.width + percentLabel.anchors.leftMargin + percentLabel.width

    DeviceBattery {
        id: battery
    }

    QGCLabel {
        id: toolbarText
        visible: false
    }

    TextMetrics {
        id: widestText
        font: percentLabel.font
        text: "100%"
    }

    Item {
        id: device
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        width: ScreenTools.defaultFontPixelHeight * (root._isTablet ? 1.3 : 2.2)
        height: ScreenTools.defaultFontPixelHeight * (root._isTablet ? 1.9 : 1.6)

        Rectangle {
            id: body
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width - (root._isTablet ? 0 : root._bezel * 4)
            height: parent.height - (root._isTablet ? 0 : root._bezel * 2)
            radius: root._bezel * 1.5
            color: root._levelColor

            Rectangle {
                id: screen
                anchors.fill: parent
                anchors.margins: root._bezel
                anchors.bottomMargin: root._isTablet ? root._bezel * 3 : root._bezel
                color: root._palette.window
            }

            // Home button of the tablet
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.bottom
                anchors.verticalCenterOffset: -root._bezel * 1.5
                visible: root._isTablet
                width: root._bezel * 1.6
                height: width
                radius: width / 2
                color: root._palette.window
            }

            Shape {
                id: bolt
                anchors.centerIn: screen
                visible: battery.charging
                width: height * 0.55
                height: screen.height * 0.85
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    fillColor: "#B8860B"
                    strokeColor: "transparent"
                    startX: bolt.width * 0.62; startY: 0
                    PathLine { x: bolt.width * 0.05; y: bolt.height * 0.56 }
                    PathLine { x: bolt.width * 0.45; y: bolt.height * 0.56 }
                    PathLine { x: bolt.width * 0.35; y: bolt.height }
                    PathLine { x: bolt.width * 0.95; y: bolt.height * 0.40 }
                    PathLine { x: bolt.width * 0.55; y: bolt.height * 0.40 }
                    PathLine { x: bolt.width * 0.62; y: 0 }
                }
            }
        }

        // Keyboard half of the laptop
        Rectangle {
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !root._isTablet
            width: parent.width
            height: root._bezel * 1.5
            radius: height / 2
            color: root._levelColor
        }
    }

    QGCLabel {
        id: percentLabel
        anchors.left: device.right
        anchors.leftMargin: ScreenTools.defaultFontPixelWidth * 0.75
        anchors.verticalCenter: parent.verticalCenter
        // As wide as the widest text, so the other indicators do not move with the charge
        width: Math.ceil(widestText.advanceWidth)
        text: battery.percent + "%"
        color: root._levelColor
    }

    Accessible.role: Accessible.StaticText
    Accessible.name: battery.charging ? qsTr("Device battery %1% (charging)").arg(battery.percent)
                                      : qsTr("Device battery %1%").arg(battery.percent)
}
