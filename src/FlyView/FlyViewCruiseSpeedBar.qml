import QtQuick

import QGroundControl
import QGroundControl.Controls

/// Sets the speed of a running mission or of the way back, as the cruise control of a car does.
Rectangle {
    id: root

    required property var vehicle
    required property var missionController
    required property real buttonSize
    /// The owner clears this while something else needs the place
    property bool placed: true

    readonly property bool dragging: dragArea.pressed
    readonly property real fullHeight: Math.max(minimumHeight, buttonSize * 3.5)
    readonly property real minimumHeight: values.height + _margin * 2

    /// Highest speed (m/s) the pilot can set now: that of the flight controller, or less while avoidance limits it
    readonly property real limit: _avoidanceLimits ? Math.min(_vehicleLimit, _avoidanceLimit) : _vehicleLimit
    /// Speed (m/s) the pilot has set, NaN for the usual one
    readonly property real target: _returning ? _returnTarget : _missionTarget

    readonly property real _step: 0.5
    readonly property real _defaultSpeedCommand: -2   // MAV_CMD_DO_CHANGE_SPEED: return to default vehicle speed
    readonly property real _minimum: Math.min(1, limit)
    readonly property real _margin: ScreenTools.defaultFontPixelHeight / 3
    readonly property var _units: QGroundControl.unitsConversion

    readonly property real _avoidanceLimit: vehicle ? vehicle.objectAvoidance.speedLimit : NaN
    readonly property bool _avoidanceLimits: !isNaN(_avoidanceLimit)
    readonly property bool _armed: !!vehicle && vehicle.armed
    readonly property bool _multirotorUnderway: _armed && vehicle.airborne && !vehicle.inFwdFlight
                                                && vehicle.haveMRSpeedLimits && vehicle.supports.guidedMode
                                                && (vehicle.flightMode === vehicle.missionFlightMode || _inReturnMode
                                                    || _avoidanceFlies)
    readonly property bool _inReturnMode: !!vehicle && vehicle.flightMode !== ""
                                          && (vehicle.flightMode === vehicle.rtlFlightMode
                                              || vehicle.flightMode === vehicle.smartRTLFlightMode)
    readonly property string _flightMode: vehicle ? vehicle.flightMode : ""
    /// Avoidance takes a mission or a return over in the mode for companion computers
    readonly property bool _avoidanceFlies: _avoidanceLimits && vehicle.offboardFlightMode !== ""
                                            && vehicle.flightMode === vehicle.offboardFlightMode
    /// Only goes down there, which the horizontal speed does not change
    readonly property bool _landing: _returning && vehicle.distanceToHome.rawValue < 5
    readonly property int _missionIndex: missionController.currentMissionIndex

    /// Stays set while avoidance flies the return
    property bool _returning: false
    property real _vehicleLimit: NaN
    property real _usualSpeed: NaN
    property real _missionTarget: NaN
    /// Only for this return: a failsafe has to come back at the usual speed
    property real _returnTarget: NaN
    property real _dragSpeed: NaN
    property real _unsent: NaN
    property bool _awaitingAnswer: false
    readonly property real _speed: {
        if (dragging && !isNaN(_dragSpeed)) {
            return _dragSpeed
        }
        return Math.min(isNaN(target) ? _usualSpeed : target, limit)
    }
    readonly property real _position: limit > _minimum ? Math.max(0, Math.min(1, (_speed - _minimum) / (limit - _minimum))) : 0

    function _text(metersPerSecond) {
        return isNaN(metersPerSecond) ? "–" : _units.metersSecondToAppSettingsSpeedUnits(metersPerSecond).toFixed(1)
    }

    function _send(metersPerSecond) {
        _unsent = metersPerSecond
        sendTimer.restart()
    }

    function _changeTarget(metersPerSecond) {
        if (_returning) {
            _returnTarget = metersPerSecond
        } else {
            _missionTarget = metersPerSecond
        }
    }

    function setTarget(metersPerSecond) {
        _changeTarget(Math.max(_minimum, Math.min(limit, metersPerSecond)))
        _send(target)
    }

    function restoreUsualSpeed() {
        _changeTarget(NaN)
        // PX4 takes up "default speed" only at the next waypoint, a speed at once. Avoidance knows only the former.
        _send(_avoidanceLimits ? _defaultSpeedCommand : _usualSpeed)
    }

    /// The flight controller forgets the speed when it starts a mission or a return
    function _resume() {
        _refreshSpeeds()
        if (_multirotorUnderway && !isNaN(target)) {
            setTarget(target)
        }
    }

    function _refreshSpeeds() {
        if (!vehicle || !vehicle.haveMRSpeedLimits) {
            return
        }
        _vehicleLimit = vehicle.maximumHorizontalSpeedMultirotorMetersSecond()
        let speed = vehicle.missionSpeedMultirotorMetersSecond()
        const items = missionController.visualItems
        for (let i = 0; !_returning && items && i < items.count; i++) {
            const item = items.get(i)
            if (item.sequenceNumber > _missionIndex) {
                break
            }
            if (!isNaN(item.specifiedFlightSpeed)) {
                speed = item.specifiedFlightSpeed
            }
        }
        _usualSpeed = speed
    }

    objectName: "flyViewCruiseSpeedBar"
    width: track.width + values.width + _margin * 3
    radius: ScreenTools.defaultBorderRadius * 2
    color: Qt.alpha(qgcPal.window, 0.88)
    visible: placed && _multirotorUnderway && limit > 0

    onVehicleChanged: {
        sendTimer.stop()
        _awaitingAnswer = false
        _missionTarget = NaN
        _returnTarget = NaN
        _refreshSpeeds()
    }
    on_MultirotorUnderwayChanged: _resume()
    on_FlightModeChanged: {
        // The bindings on the mode may not be up to date yet
        if (_flightMode !== "" && (_flightMode === vehicle.rtlFlightMode || _flightMode === vehicle.smartRTLFlightMode)) {
            _returning = true
        } else if (!_avoidanceLimits || _flightMode !== vehicle.offboardFlightMode) {
            _returning = false
        }
    }
    on_ReturningChanged: {
        _returnTarget = NaN
        if (_returning && !isNaN(_missionTarget)) {
            // The speed of the mission may still reach the vehicle after the return has started
            _refreshSpeeds()
            restoreUsualSpeed()
        } else {
            _resume()
        }
    }
    on_MissionIndexChanged: {
        // A speed in the plan replaces that of the pilot on the way
        if (!_returning) {
            _resume()
        }
    }
    on_ArmedChanged: {
        if (!_armed && !(isNaN(_missionTarget) && isNaN(_returnTarget))) {
            _missionTarget = NaN
            _returnTarget = NaN
            _send(_defaultSpeedCommand)
        }
    }
    // Without this the vehicle would speed up on its own once avoidance ends
    onLimitChanged: {
        if (_multirotorUnderway && target > limit) {
            setTarget(limit)
        }
    }

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    DeadMouseArea {
        anchors.fill: parent
    }

    Timer {
        id: sendTimer
        interval: 200
        // The next command fails while the vehicle has not answered the last one
        repeat: true
        onTriggered: {
            if (root._awaitingAnswer) {
                return
            }
            stop()
            if (root.vehicle) {
                root._awaitingAnswer = true
                root.vehicle.guidedModeChangeGroundSpeedMetersSecond(root._unsent)
            }
        }
    }

    Item {
        id: track

        readonly property real _travel: height - handle.height

        x: root._margin
        y: root._margin
        height: parent.height - root._margin * 2
        width: root.buttonSize
        enabled: !root._landing
        opacity: enabled ? 1 : 0.35

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: ScreenTools.defaultFontPixelWidth
            height: parent.height
            radius: width / 2
            color: qgcPal.button

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: parent.height - handle.y - handle.height / 2
                radius: width / 2
                color: qgcPal.colorGreen
            }
        }

        Rectangle {
            id: handle
            objectName: "cruiseSpeedHandle"
            anchors.horizontalCenter: parent.horizontalCenter
            y: track._travel * (1 - root._position)
            width: root.buttonSize * 0.8
            height: root.buttonSize * 0.5
            radius: height / 2
            color: root.dragging ? qgcPal.buttonHighlight : qgcPal.textPrimary
        }

        // Moves the speed by the way of the finger, so that a mere touch changes nothing
        MouseArea {
            id: dragArea

            property real _startY: 0
            property real _startSpeed: 0

            anchors.fill: parent
            preventStealing: true
            onPressed: (mouse) => {
                _startY = mouse.y
                _startSpeed = root._speed
                root._dragSpeed = NaN
            }
            onPositionChanged: (mouse) => {
                if (track._travel <= 0 || (isNaN(root._dragSpeed) && Math.abs(mouse.y - _startY) < drag.threshold)) {
                    return
                }
                const speed = _startSpeed + (_startY - mouse.y) / track._travel * (root.limit - root._minimum)
                root._dragSpeed = Math.max(root._minimum, Math.min(root.limit, Math.round(speed / root._step) * root._step))
            }
            onReleased: {
                if (!isNaN(root._dragSpeed)) {
                    root.setTarget(root._dragSpeed)
                }
                root._dragSpeed = NaN
            }
            onCanceled: root._dragSpeed = NaN
        }
    }

    Column {
        id: values
        anchors.left: track.right
        anchors.leftMargin: root._margin
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(speedLabel.implicitWidth, unitLabel.implicitWidth, limitLabel.implicitWidth,
                        avoidanceLabel.implicitWidth, restoreButton.implicitWidth)

        QGCLabel {
            id: speedLabel
            objectName: "cruiseSpeedValue"
            anchors.horizontalCenter: parent.horizontalCenter
            text: root._text(root._speed)
            color: isNaN(root.target) && !root.dragging ? qgcPal.textPrimary : qgcPal.colorGreen
            font.pointSize: ScreenTools.largeFontPointSize
            font.bold: true
        }

        QGCLabel {
            id: unitLabel
            anchors.horizontalCenter: parent.horizontalCenter
            text: root._units.appSettingsSpeedUnitsString
            font.pointSize: ScreenTools.smallFontPointSize
        }

        QGCLabel {
            id: limitLabel
            objectName: "cruiseSpeedLimit"
            anchors.horizontalCenter: parent.horizontalCenter
            text: root._landing ? qsTr("Landing") : qsTr("Max %1").arg(root._text(root.limit))
            font.pointSize: ScreenTools.smallFontPointSize
        }

        QGCLabel {
            id: avoidanceLabel
            objectName: "cruiseSpeedAvoidance"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: root._avoidanceLimits
            text: root.vehicle && root.vehicle.objectAvoidance.plannerActive ? qsTr("Avoidance on") : qsTr("Avoidance limit")
            color: qgcPal.colorOrange
            font.pointSize: ScreenTools.smallFontPointSize
        }

        Item {
            width: parent.width
            height: root._margin
        }

        QGCButton {
            id: restoreButton
            objectName: "cruiseSpeedRestore"
            width: parent.width
            height: Math.max(implicitHeight, root.buttonSize * 0.7)
            text: qsTr("Usual speed")
            enabled: !isNaN(root.target) && !root._landing
            onClicked: root.restoreUsualSpeed()
        }
    }

    Connections {
        target: root.vehicle

        function onMavCommandResult(vehicleId, targetComponent, command, ackResult, failureCode) {
            if (command !== MAVLinkEnums.MAV_CMD_DO_CHANGE_SPEED) {
                return
            }
            root._awaitingAnswer = false
            if (ackResult !== MAVLinkEnums.MAV_RESULT_ACCEPTED && !sendTimer.running) {
                root._changeTarget(NaN)
            }
        }
    }

    Component.onCompleted: _refreshSpeeds()
}
