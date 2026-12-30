import QtQuick

import QGroundControl

/// Object which exposes vehicle distanceSensors FactGroup information for use in UI
QtObject {
    id: root

    property var    vehicle

    property bool   telemetryAvailable: vehicle ? vehicle.distanceSensors.telemetryAvailable : false

    signal rotationValueChanged ///< Signalled when any available rotation value changes
    signal changed              ///< Signalled when anything the levels are made from changes

    /// What is known of a sector. Unknown is no sensor or no data, which doesn't mean that nothing is there.
    enum Level { Unknown, Free, Caution, Danger }

    readonly property bool  available:      _distanceSensors ? _distanceSensors.proximityAvailable : false
    readonly property bool  stale:          _distanceSensors ? _distanceSensors.proximityStale : false

    /// Metres, clockwise from the nose every 45 degrees. Unlike the values below these are not held back for display.
    readonly property var   distances:      _distanceSensors ? Array.from(_distanceSensors.proximityDistances) : []
    readonly property var   levels:         distances.map((distance, sector) => _level(distance, sector))
    readonly property int   nearestSector:  nearestOf([ 0, 1, 2, 3, 4, 5, 6, 7 ])
    readonly property int   nearestLevel:   nearestSector < 0 ? _unknownLevel : levels[nearestSector]
    readonly property string nearestText:   nearestSector < 0 ? "–" : distanceText(nearestSector)

    // Qt 6.12.0 searches the imports for the name of a type each time another object uses it, which takes too long for
    // what runs several times per message
    readonly property int   _unknownLevel:  ProximityRadarValues.Unknown
    readonly property int   _freeLevel:     ProximityRadarValues.Free
    readonly property int   _cautionLevel:  ProximityRadarValues.Caution
    readonly property int   _dangerLevel:   ProximityRadarValues.Danger

    readonly property var   _settings:      QGroundControl.settingsManager.flyViewSettings
    readonly property real  _danger:        _settings.obstacleDangerDistance.rawValue
    readonly property real  _caution:       Math.max(_danger, _settings.obstacleCautionDistance.rawValue)
    readonly property real  _halfFov:       _settings.obstacleSensorFov.rawValue / 2
    readonly property real  _range:         _distanceSensors ? _distanceSensors.maxDistance.rawValue : NaN

    function _level(distance, sector) {
        if (isNaN(distance)) {
            return _unknownLevel
        }
        // The end of a short range is not an obstacle
        if (_beyondRange(distance)) {
            // Autopilots report the full range for directions no sensor looks at
            const seen = seenPart(sector)
            return seen.to <= seen.from ? _unknownLevel : _freeLevel
        }
        if (distance < _danger) {
            return _dangerLevel
        }
        return distance < _caution ? _cautionLevel : _freeLevel
    }

    function _beyondRange(distance) {
        return !(distance < _range * 0.99)
    }

    /// The part of a sector the sensors cover, in degrees clockwise from the nose. Empty if to is not above from.
    function seenPart(sector) {
        const center = sector * 45
        const from = center + (_distanceSensors ? _distanceSensors.proximityCoveredFrom[sector] : -22.5)
        const to = center + (_distanceSensors ? _distanceSensors.proximityCoveredTo[sector] : 22.5)
        if (_halfFov >= 180) {
            return { from: from, to: to }
        }
        const turn = sector > 4 ? 360 : 0
        return { from: Math.max(from, turn - _halfFov), to: Math.min(to, turn + _halfFov) }
    }

    /// Where the filling of a sector begins between the vehicle (0) and the rim (1)
    function fillStart(sector) {
        return Math.min(0.85, Math.max(0, distances[sector] / (_caution * 1.5)))
    }

    /// The one with the nearest obstacle, -1 if nothing is known of any
    function nearestOf(sectors) {
        let nearest = -1
        for (const sector of sectors) {
            if (sector < levels.length && levels[sector] !== _unknownLevel &&
                    (nearest < 0 || distances[sector] < distances[nearest])) {
                nearest = sector
            }
        }
        return nearest
    }

    function distanceText(sector) {
        const conversion = QGroundControl.unitsConversion
        const distance = conversion.metersToAppSettingsHorizontalDistanceUnits(distances[sector])
        const units = conversion.appSettingsHorizontalDistanceUnitsString
        return _beyondRange(distances[sector]) ? "> " + distance.toFixed(0) + " " + units : distance.toFixed(1) + " " + units
    }

    readonly property Connections _coverage: Connections {
        target: root._distanceSensors
        function onProximityCoverageChanged() { root.changed() }
    }

    onLevelsChanged: changed()
    onStaleChanged: changed()

    property real   rotationNoneValue:      _distanceSensors ? _distanceSensors.rotationNone.value : NaN
    property real   rotationYaw45Value:     _distanceSensors ? _distanceSensors.rotationYaw45.value : NaN
    property real   rotationYaw90Value:     _distanceSensors ? _distanceSensors.rotationYaw90.value : NaN
    property real   rotationYaw135Value:    _distanceSensors ? _distanceSensors.rotationYaw135.value : NaN
    property real   rotationYaw180Value:    _distanceSensors ? _distanceSensors.rotationYaw180.value : NaN
    property real   rotationYaw225Value:    _distanceSensors ? _distanceSensors.rotationYaw225.value : NaN
    property real   rotationYaw270Value:    _distanceSensors ? _distanceSensors.rotationYaw270.value : NaN
    property real   rotationYaw315Value:    _distanceSensors ? _distanceSensors.rotationYaw315.value : NaN
    property real   maxDistance:            _distanceSensors ? _distanceSensors.maxDistance.value : NaN

    property var    rgRotationValues:           [ rotationNoneValue, rotationYaw45Value, rotationYaw90Value, rotationYaw135Value, rotationYaw180Value, rotationYaw225Value, rotationYaw270Value, rotationYaw315Value ]

    property var    _distanceSensors:       vehicle ? vehicle.distanceSensors : null

    onRotationNoneValueChanged:     rotationValueChanged()
    onRotationYaw45ValueChanged:    rotationValueChanged()
    onRotationYaw90ValueChanged:    rotationValueChanged()
    onRotationYaw135ValueChanged:   rotationValueChanged()
    onRotationYaw180ValueChanged:   rotationValueChanged()
    onRotationYaw225ValueChanged:   rotationValueChanged()
    onRotationYaw270ValueChanged:   rotationValueChanged()
    onRotationYaw315ValueChanged:   rotationValueChanged()
}
