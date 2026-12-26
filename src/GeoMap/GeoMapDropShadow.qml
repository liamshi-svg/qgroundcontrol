/****************************************************************************
 *
 * (c) 2009-2024 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

import QtQuick
import QtPositioning

import QGroundControl
import QGroundControl.Controls
import QGroundControl.GeoMap

/// Ground shadow under a floating marker's drop line: a spot of the marker's
/// size, foreshortened as level ground is. Drawn on the screen about a single
/// projected point: projecting a rim onto the terrain for every marker takes
/// most of the time of each move of the camera. Instantiate as a direct child
/// of the marker's GeoMapItem — the item repositions itself in viewport
/// coordinates and this undoes that offset (screen-space geometry).
/// Also owns the marker-to-ground drop computation (dropLength /
/// dropLineScale) shared with the delegate3D's GeoMapDropLine, since the
/// shadow already samples the terrain under the marker.
Item {
    id: root

    property var geoItem            ///< Owning GeoMapItem (the marker)
    property real indicatorSize: 0  ///< Marker diameter in pixels; sets the shadow radius

    readonly property var scene: geoItem ? geoItem.scene : null
    readonly property var surfaceModel: geoItem ? geoItem.surfaceModel : null

    /// Scene-space length of the drop line from marker to the rendered
    /// terrain (tracks terrainScale, so it flattens in lockstep with the
    /// anchor z); 0 for clamped markers, so they show no line
    readonly property real dropLength: {
        if (!scene || !geoItem || geoItem.altitudeMode !== GeoMapItem.Absolute || isNaN(geoItem.coordinate.altitude)) {
            return 0
        }
        const drop = (geoItem.coordinate.altitude - _groundHeight) * scene.verticalScale * scene.terrainScale
        return isFinite(drop) ? Math.max(0, drop) : 0
    }

    /// Drop line diameter: constant apparent width, like the marker
    /// (built-in QtQuick3D meshes are 100 units across)
    readonly property real dropLineScale: _camera
        ? (ScreenTools.defaultFontPixelHeight / 8) * _camera.distance * _camera.unitsPerPixelAtUnitDistance / 100
        : 0

    /// false: neither marker nor shadow are within the viewport. The shadow is not projected for the ones nobody
    /// sees
    readonly property bool onScreen: {
        if (!_camera || !geoItem || geoItem.cameraDepth <= 0) {
            return false
        }
        // The shadow is no farther from the marker than the drop line is long, the perspective aside
        const reach = indicatorSize + (2 * dropLength / (geoItem.cameraDepth * _camera.unitsPerPixelAtUnitDistance))
        return geoItem.x > -reach && geoItem.x < _camera.viewportSize.width + reach
               && geoItem.y > -reach && geoItem.y < _camera.viewportSize.height + reach
    }

    readonly property var _camera: scene ? scene.camera : null

    // Rendered-terrain height (true meters) under the marker; terrainHeightAt
    // is not a binding dependency, so re-sampled explicitly as terrain tiles
    // arrive and when the marker moves. Keyed on lat/lon so altitude-only
    // coordinate changes (e.g. terrain-bias updates) skip the resample.
    property real _groundHeight: 0
    readonly property real _latitude: geoItem ? geoItem.coordinate.latitude : NaN
    readonly property real _longitude: geoItem ? geoItem.coordinate.longitude : NaN

    function _updateGroundHeight() {
        _groundHeight = (surfaceModel && geoItem && geoItem.coordinate.isValid)
            ? surfaceModel.terrainHeightAt(geoItem.coordinate) : 0
    }

    x: geoItem ? -geoItem.x : 0
    y: geoItem ? -geoItem.y : 0
    visible: dropLength > 0 && onScreen
    opacity: scene ? scene.terrainScale : 0

    onSurfaceModelChanged: _updateGroundHeight()
    on_LatitudeChanged: _updateGroundHeight()
    on_LongitudeChanged: _updateGroundHeight()

    GeoMapItem {
        objectName: "geoMapDropShadowSpot"
        width: root.indicatorSize
        height: width
        anchorPoint: Qt.point(width / 2, height / 2)
        scene: root.scene
        altitudeMode: GeoMapItem.Absolute
        // No coordinate to project while hidden
        coordinate: root.visible && root.geoItem
            ? QtPositioning.coordinate(root._latitude, root._longitude, root._groundHeight)
            : QtPositioning.coordinate()

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            // Translucent black (ADS-B shadow convention) so the colored drop line
            // stays visible where it meets the shadow
            color: Qt.alpha("black", 0.35)

            transform: Scale {
                origin.y: root.indicatorSize / 2
                yScale: root._camera ? Math.cos(root._camera.tilt * Math.PI / 180) : 1
            }
        }
    }

    Connections {
        target: root.surfaceModel
        function onTerrainHeightsChanged() { root._updateGroundHeight() }
    }

    Component.onCompleted: _updateGroundHeight()
}
