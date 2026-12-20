pragma ComponentBehavior: Bound

import QtQuick

Item {
    id: root
    required property var monitor
    required property var center
    required property real zoomLevel
    required property var coordinateAt
    property var projection
    readonly property var polygons: _result.polygons ?? []
    readonly property var yellowLines: _result.yellowLines ?? []
    readonly property bool limited: _result.limited ?? false
    property var _result: ({})
    property var _coverage: null
    property real _coverageZoom: 0

    function _worldBounds() {
        const center = root.center
        if (!center.isValid || width <= 0 || height <= 0) {
            return null
        }
        const bounds = { south: 90, west: 360, north: -90, east: -360 }
        for (let row = 0; row <= 2; ++row) {
            for (let column = 0; column <= 2; ++column) {
                const point = Qt.point(width * column / 2, height * row / 2)
                const coordinate = root.coordinateAt(point)
                if (!coordinate.isValid) {
                    continue
                }
                const longitude = center.longitude + ((coordinate.longitude - center.longitude + 540) % 360) - 180
                bounds.south = Math.min(bounds.south, coordinate.latitude)
                bounds.north = Math.max(bounds.north, coordinate.latitude)
                bounds.west = Math.min(bounds.west, longitude)
                bounds.east = Math.max(bounds.east, longitude)
            }
        }
        if (root.zoomLevel <= 2) {
            bounds.west = center.longitude - 180
            bounds.east = center.longitude + 180
        }
        return bounds.south < bounds.north && bounds.west < bounds.east ? bounds : null
    }

    function _schedule() {
        if (!visible) {
            refresh.stop()
            _result = ({})
            _coverage = null
            return
        }
        if (!refresh.running) {
            refresh.start()
        }
    }

    function _update() {
        const bounds = _worldBounds()
        if (!bounds) {
            return
        }
        if (_coverage && Math.abs(zoomLevel - _coverageZoom) < 0.5
            && bounds.south >= _coverage.south && bounds.north <= _coverage.north
            && bounds.west >= _coverage.west && bounds.east <= _coverage.east) {
            return
        }
        const latitudeMargin = (bounds.north - bounds.south) * 0.20
        const longitudeMargin = (bounds.east - bounds.west) * 0.20
        const expanded = { south: bounds.south - latitudeMargin, north: bounds.north + latitudeMargin,
                           west: bounds.west - longitudeMargin, east: bounds.east + longitudeMargin }
        const result = monitor.mapPolygons(expanded.south, expanded.west, expanded.north, expanded.east)
        if (result.polygons !== undefined) {
            _result = result
            _coverage = expanded
            _coverageZoom = zoomLevel
        }
    }

    onVisibleChanged: _schedule()
    onProjectionChanged: _schedule()
    onZoomLevelChanged: _schedule()
    onWidthChanged: _schedule()
    onHeightChanged: _schedule()
    Component.onCompleted: _schedule()

    Timer {
        id: refresh
        interval: 120
        onTriggered: root._update()
    }

    Connections {
        target: root.monitor
        function onCatalogChanged() {
            root._coverage = null
            root._schedule()
        }
    }

}
