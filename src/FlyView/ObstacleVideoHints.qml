import QtQuick

import QGroundControl
import QGroundControl.Controls
import QGroundControl.FlyView

/// Lights up the edge of the video on the side of a close obstacle, and leaves the middle of the picture alone.
Item {
    id: root

    property var vehicle
    property bool fullSize: true

    // The top edge stands for ahead, which is wrong for a picture of the ground
    readonly property real _lookingDown: -45
    readonly property var _gimbal: vehicle ? vehicle.gimbalController.activeGimbal : null
    readonly property bool _looksAhead: !_gimbal || !(_gimbal.absolutePitch.rawValue < _lookingDown)
    readonly property real _depth: ScreenTools.defaultFontPixelHeight * (fullSize ? 1.5 : 0.4)

    visible: QGroundControl.settingsManager.flyViewSettings.showObstacleVideoHints.rawValue && values.available &&
             !values.stale && _looksAhead

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    ProximityRadarValues {
        id: values
        vehicle: root.vehicle
    }

    component EdgeHint: Item {
        id: hint

        required property var sectors
        required property int edge

        readonly property int sector: values.nearestOf(sectors)
        readonly property int level: sector < 0 ? ProximityRadarValues.Unknown : values.levels[sector]
        readonly property bool _danger: level === ProximityRadarValues.Danger
        readonly property color _color: _danger ? qgcPal.colorRed : qgcPal.colorYellow

        visible: level >= ProximityRadarValues.Caution

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                orientation: hint.edge === Qt.TopEdge ? Gradient.Vertical : Gradient.Horizontal
                GradientStop {
                    position: hint.edge === Qt.RightEdge ? 1 : 0
                    color: hint._color
                }
                GradientStop {
                    position: hint.edge === Qt.RightEdge ? 0 : 1
                    color: "transparent"
                }
            }
        }

        Rectangle {
            anchors.horizontalCenter: hint.edge === Qt.TopEdge ? parent.horizontalCenter : undefined
            anchors.verticalCenter: hint.edge === Qt.TopEdge ? undefined : parent.verticalCenter
            anchors.top: hint.edge === Qt.TopEdge ? parent.top : undefined
            anchors.left: hint.edge === Qt.LeftEdge ? parent.left : undefined
            anchors.right: hint.edge === Qt.RightEdge ? parent.right : undefined
            width: distance.width + ScreenTools.defaultFontPixelWidth * 2
            height: distance.height
            radius: height * 0.25
            color: qgcPal.mapWidgetBorderDark
            opacity: 0.8
            visible: root.fullSize

            QGCLabel {
                id: distance
                anchors.centerIn: parent
                text: hint.sector < 0 ? "" : values.distanceText(hint.sector)
                color: hint._color
                font.bold: hint._danger
                font.pointSize: ScreenTools.largeFontPointSize
            }
        }
    }

    EdgeHint {
        objectName: "obstacleHintAhead"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: root._depth * (_danger ? 1.5 : 1)
        sectors: [0]
        edge: Qt.TopEdge
    }

    EdgeHint {
        objectName: "obstacleHintRight"
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: root._depth * (_danger ? 1.5 : 1)
        sectors: [1, 2]
        edge: Qt.RightEdge
    }

    EdgeHint {
        objectName: "obstacleHintLeft"
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: root._depth * (_danger ? 1.5 : 1)
        sectors: [6, 7]
        edge: Qt.LeftEdge
    }
}
