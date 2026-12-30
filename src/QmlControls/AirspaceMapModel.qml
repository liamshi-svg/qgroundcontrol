pragma ComponentBehavior: Bound

import QtQuick

Item {
    id: root
    required property var monitor
    required property var center
    required property real zoomLevel
    required property var coordinateAt
    property var projection
    readonly property ListModel polygons: ListModel { }     ///< "key" of each polygon, for monitor.mapPolygon()
    readonly property ListModel yellowLines: ListModel { }  ///< "key" of each line, for monitor.mapYellowLine()
    readonly property bool limited: _limited
    property bool _limited: false
    property var _changes: []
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

    function _clear() {
        refresh.stop()
        apply.stop()
        _changes = []
        polygons.clear()
        yellowLines.clear()
        _limited = false
        _coverage = null
    }

    // Shapes that stay are left alone: a shape is costly to make, as a map drapes it over the terrain
    function _changesFor(model, keys) {
        const missing = new Set(keys)
        const changes = []
        for (let i = 0; i < model.count; ++i) {
            const key = model.get(i).key
            if (!missing.delete(key)) {
                changes.push({ model: model, key: key, add: false })
            }
        }
        missing.forEach((key) => changes.push({ model: model, key: key, add: true }))
        return changes
    }

    // A few at a time: all at once would block the application, and with it the virtual joystick, for seconds
    function _applyChanges() {
        const deadline = Date.now() + 5
        while (_changes.length > 0 && Date.now() < deadline) {
            const change = _changes.shift()
            if (change.add) {
                change.model.append({ key: change.key })
                continue
            }
            for (let i = 0; i < change.model.count; ++i) {
                if (change.model.get(i).key === change.key) {
                    change.model.remove(i)
                    break
                }
            }
        }
        if (_changes.length === 0) {
            apply.stop()
        }
    }

    function _schedule() {
        if (!visible) {
            _clear()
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
            _limited = result.limited
            _changes = _changesFor(polygons, result.polygons).concat(_changesFor(yellowLines, result.yellowLines))
            apply.start()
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

    Timer {
        id: apply
        interval: 16
        repeat: true
        onTriggered: root._applyChanges()
    }

    Connections {
        target: root.monitor
        function onCatalogChanged() {
            root._clear()
            root._schedule()
        }
    }

}
