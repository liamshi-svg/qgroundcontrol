import QtQuick
import QtQuick.Shapes

import QGroundControl
import QGroundControl.Controls
import QGroundControl.Toolbar

Item {
    id: root

    readonly property bool showIndicator: battery.available
    readonly property var _palette: QGroundControl.globalPalette
    readonly property real _bodyWidth: ScreenTools.defaultFontPixelHeight * 1.5
    readonly property real _bodyHeight: ScreenTools.defaultFontPixelHeight * 2
    readonly property real _capHeight: _bodyHeight * 0.08
    readonly property real _border: Math.max(1, Math.round(_bodyWidth * 0.07))
    readonly property color _levelColor: battery.percent <= 15 ? _palette.errorIndicator
                                         : battery.percent <= 30 ? _palette.colorYellow
                                         : toolbarText.color

    width: _bodyWidth

    DeviceBattery {
        id: battery
    }

    QGCLabel {
        id: toolbarText
        visible: false
    }

    Rectangle {
        id: cap
        anchors.horizontalCenter: body.horizontalCenter
        anchors.bottom: body.top
        width: root._bodyWidth * 0.4
        height: root._capHeight
        color: root._levelColor
    }

    Rectangle {
        id: body
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: root._capHeight / 2
        width: root._bodyWidth
        height: root._bodyHeight
        color: "transparent"
        border.color: root._levelColor
        border.width: root._border
        radius: width * 0.15

        Rectangle {
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottomMargin: root._border * 2
            width: parent.width - root._border * 4
            height: Math.max(0, (parent.height - root._border * 4) * battery.percent / 100)
            color: root._levelColor
            opacity: 0.45
            radius: parent.radius * 0.5
        }

        Shape {
            id: bolt
            anchors.centerIn: parent
            visible: battery.charging
            width: parent.width * 0.62
            height: parent.height * 0.8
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

        QGCLabel {
            anchors.centerIn: parent
            text: battery.percent
            renderType: Text.NativeRendering
            font.pointSize: ScreenTools.smallFontPointSize
            font.bold: true
        }
    }

    Accessible.role: Accessible.StaticText
    Accessible.name: battery.charging ? qsTr("Device battery %1% (charging)").arg(battery.percent)
                                      : qsTr("Device battery %1%").arg(battery.percent)
}
