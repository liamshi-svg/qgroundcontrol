import QtQuick
import QtPositioning

/// Glides from one reported position to the next in the time between two reports, as the reports are seldom compared
/// to the frames of the display. So it is one report behind, but never where the vehicle hasn't been.
QtObject {
    id: root

    property var target: QtPositioning.coordinate() ///< The reported position
    property bool enabled: false                    ///< false: coordinate jumps to each target
    property var coordinate: target                 ///< Where to draw the vehicle
    property bool gliding: false                    ///< advance has to be called for each frame

    // Farther or later than this the vehicle was not flying there in view
    readonly property real _maxDistanceMeters: 100
    readonly property real _maxIntervalMs: 1500
    // Not worth drawing the map again for each frame
    readonly property real _minDistanceMeters: 0.1

    property var _from: QtPositioning.coordinate()
    property real _elapsed: 0
    property real _duration: 0
    property real _intervalMs: 250
    property real _lastReportMs: 0

    function advance(seconds) {
        if (!gliding) {
            return
        }
        _elapsed += seconds
        const part = _elapsed / _duration
        if (part >= 1) {
            _jump()
            return
        }
        const position = _from.atDistanceAndAzimuth(_from.distanceTo(target) * part, _from.azimuthTo(target))
        position.altitude = _from.altitude + ((target.altitude - _from.altitude) * part)
        coordinate = position
    }

    function _jump() {
        gliding = false
        coordinate = target
    }

    function _targetReported() {
        const now = Date.now()
        const interval = now - _lastReportMs
        _lastReportMs = now
        if (!enabled || !target.isValid || !coordinate.isValid || interval > _maxIntervalMs) {
            _jump()
            return
        }
        const distance = coordinate.distanceTo(target)
        const climb = Math.abs(target.altitude - coordinate.altitude)
        if (!(climb <= _maxDistanceMeters) || distance > _maxDistanceMeters || Math.max(distance, climb) < _minDistanceMeters) {
            _jump()
            return
        }
        // Reports come unevenly: a little longer than their usual interval avoids stops in between
        _intervalMs += (interval - _intervalMs) * 0.2
        _duration = Math.max(50, Math.min(500, _intervalMs * 1.2)) / 1000
        _from = coordinate
        _elapsed = 0
        gliding = true
    }

    onTargetChanged: _targetReported()
    onEnabledChanged: {
        if (!enabled) {
            _jump()
        }
    }
}
