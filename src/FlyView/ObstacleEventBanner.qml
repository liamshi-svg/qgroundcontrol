import QtQuick

import QGroundControl
import QGroundControl.Controls

/// Tells what the vehicle's obstacle avoidance reports in its status texts.
Rectangle {
    id: root
    objectName: "obstacleEventBanner"

    property var vehicle
    readonly property alias text: label.text

    property bool _sensorLost: false
    property bool _warning: false

    function _clear() {
        hideTimer.stop()
        if (_sensorLost) {
            _show(qsTr("Obstacle sensor lost. A return goes on without it, watch out"), true)
            hideTimer.stop()
        } else {
            label.text = ""
        }
    }

    function _show(message, warning) {
        label.text = message
        _warning = warning
        hideTimer.restart()
    }

    function handleText(text) {
        const passed = text.match(/^WAYPOINT (\d+) PASSED CLOSE TO OBSTACLE/)
        const passedAbove = text.match(/^WAYPOINT (\d+) PASSED ABOVE/)
        if (passed) {
            _show(qsTr("Obstacle at waypoint %1, taken as passed").arg(passed[1]), false)
        } else if (passedAbove) {
            _show(qsTr("Passed above waypoint %1").arg(passedAbove[1]), false)
        } else if (text.startsWith("CLIMBING OVER OBSTACLE")) {
            _show(qsTr("Climbing over the obstacle"), false)
        } else if (text.startsWith("OBSTACLE TOO CLOSE, STOPPED")) {
            _show(qsTr("Obstacle too close, stopped"), true)
        } else if (text.startsWith("NO WAY TO WAYPOINT, STOPPED")) {
            _show(qsTr("No way to the waypoint, stopped"), true)
        } else if (text.startsWith("NO WAY HOME, TAKE OVER")) {
            _show(qsTr("No way home found, take over"), true)
        } else if (text.startsWith("OBSTACLE SENSOR LOST")) {
            _sensorLost = true
            _clear()
        } else if (text.startsWith("OBSTACLE SENSOR OK")) {
            _sensorLost = false
            _show(qsTr("Obstacle sensor works again"), false)
        } else if (text.startsWith("AVOIDANCE FAULT, STOPPED")) {
            _show(qsTr("Obstacle avoidance failed, stopped"), true)
        } else if (text.startsWith("AVOIDANCE BLOCKED, STOPPED")) {
            _show(qsTr("Avoidance command can't be carried out, stopped"), true)
        } else if (text.startsWith("NO PLACE TO LAND, STOPPED")) {
            _show(qsTr("No place to land, stopped"), true)
        } else if (text.startsWith("ROUTE PLANNER OFF")) {
            _show(qsTr("Route planner off, the autopilot's own avoidance is used"), false)
        } else if (text.startsWith("NOSE NOT TURNED, GOING ON")) {
            _show(qsTr("Nose not turned, going on"), false)
        }
    }

    width: label.width + ScreenTools.defaultFontPixelWidth * 4
    height: label.height + ScreenTools.defaultFontPixelHeight * 0.5
    radius: ScreenTools.defaultFontPixelHeight * 0.25
    color: _warning ? qgcPal.colorRed : qgcPal.window
    visible: label.text !== ""

    onVehicleChanged: {
        _sensorLost = false
        _clear()
    }

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    Connections {
        target: root.vehicle
        function onTextMessageReceived(sysid, componentid, severity, text, description) { root.handleText(text) }
    }

    Timer {
        id: hideTimer
        interval: 8000
        onTriggered: root._clear()
    }

    QGCLabel {
        id: label
        anchors.centerIn: parent
        color: root._warning ? qgcPal.indicatorText : qgcPal.textPrimary
        font.pointSize: ScreenTools.mediumFontPointSize
        font.bold: root._warning
    }
}
