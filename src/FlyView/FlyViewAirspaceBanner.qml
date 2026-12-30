import QtQuick

import QGroundControl
import QGroundControl.Controls
import QGroundControl.Toolbar

/// Tells the restrictions of a yellow zone, a zone ahead and missing airspace data, without getting in the way.
/// Stops the vehicle before a red zone if that is turned on.
Rectangle {
    id: root
    objectName: "flyViewAirspaceBanner"

    required property var vehicle
    property real maximumWidth: ScreenTools.defaultFontPixelWidth * 64
    readonly property alias text: label.text

    readonly property var _monitor: mainWindow.civilAirspaceMonitor
    readonly property bool _enabled: mainWindow.civilAirspaceEnabled
    readonly property bool _dataMissing: !_enabled || _monitor.state === AirspaceMonitor.MissingData
    readonly property bool _approaching: _enabled && !!vehicle && _monitor.approachZone !== AirspaceMonitor.Clear
    readonly property bool _redAhead: _approaching && _monitor.approachZone === AirspaceMonitor.Red
    readonly property bool _danger: _stopped || _redAhead
    property bool _stopped: false
    property string _notice: ""
    readonly property string _ahead: {
        if (!_approaching) {
            return ""
        }
        const name = _monitor.approachDetail.split("\n")[0]
        return _redAhead ? qsTr("No-fly zone in about %1 s: %2").arg(_monitor.approachSeconds).arg(name)
                         : qsTr("Restricted zone in about %1 s: %2").arg(_monitor.approachSeconds).arg(name)
    }

    function _show(notice) {
        _notice = notice
        noticeTimer.restart()
    }

    function _tellMissingData() {
        if (vehicle && _dataMissing) {
            _show(_enabled ? qsTr("No airspace data is loaded: no-fly and restricted zones are not shown and there are no alerts")
                           : qsTr("Airspace alerts are turned off: there are no alerts for no-fly and restricted zones"))
        }
    }

    function _mayStop() {
        return AccessController.airspaceOptions.stop && vehicle && vehicle.armed && vehicle.underway
                && vehicle.supports.pauseVehicle && !vehicle.fixedWing && !vehicle.vtolInFwdFlight && !vehicle.landing
                && ![vehicle.rtlFlightMode, vehicle.smartRTLFlightMode, vehicle.landFlightMode].includes(vehicle.flightMode)
    }

    width: label.width + closeButton.width + ScreenTools.defaultFontPixelWidth * 3
    height: Math.max(label.height, closeButton.height) + ScreenTools.defaultFontPixelHeight * 0.5
    radius: ScreenTools.defaultFontPixelHeight * 0.5
    color: _danger ? qgcPal.errorIndicator : qgcPal.alertBackground
    visible: label.text !== ""

    onVehicleChanged: {
        _stopped = false
        _notice = ""
        _tellMissingData()
    }
    on_DataMissingChanged: {
        _notice = ""
        _tellMissingData()
    }

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    QGCLabel {
        id: label
        anchors.left: parent.left
        anchors.leftMargin: ScreenTools.defaultFontPixelWidth * 1.5
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(implicitWidth, root.maximumWidth - closeButton.width - ScreenTools.defaultFontPixelWidth * 3)
        text: root._stopped ? qsTr("Stopped before a no-fly zone") : root._ahead || root._notice
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        maximumLineCount: 6
        elide: Text.ElideRight
        color: root._danger ? qgcPal.indicatorText : qgcPal.alertText
        font.bold: root._danger
    }

    QGCColoredImage {
        id: closeButton
        objectName: "flyViewAirspaceBannerClose"
        anchors.right: parent.right
        anchors.rightMargin: ScreenTools.defaultFontPixelWidth
        anchors.verticalCenter: parent.verticalCenter
        width: visible ? ScreenTools.defaultFontPixelHeight : 0
        height: width
        source: "/res/XDelete.svg"
        fillMode: Image.PreserveAspectFit
        color: label.color
        // An alert about what is ahead stays as long as it is true
        visible: !root._stopped && root._ahead === ""

        QGCMouseArea {
            anchors.fill: parent
            anchors.margins: -ScreenTools.defaultFontPixelHeight * 0.5
            onClicked: root._notice = ""
        }
    }

    Timer {
        id: noticeTimer
        interval: 20000
        onTriggered: root._notice = ""
    }

    Timer {
        id: stoppedTimer
        interval: 8000
        onTriggered: root._stopped = false
    }

    Connections {
        target: root._monitor

        function onYellowAlert(newReasons) {
            if (root._enabled && root.vehicle) {
                root._show(qsTr("Restricted zone: %1").arg(Array.from(newReasons).join("\n")))
            }
        }

        function onResultChanged() {
            if (root._monitor.state === AirspaceMonitor.Clear) {
                root._notice = ""
            }
        }

        function onStopNeeded() {
            if (!root._enabled || !root._mayStop()) {
                return
            }
            root._stopped = true
            stoppedTimer.restart()
            root._monitor.announceStop()
            root.vehicle.pauseVehicle()
        }
    }
}
