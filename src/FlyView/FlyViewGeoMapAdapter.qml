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
import QGroundControl.FlightMap
import QGroundControl.GeoMap

/// Hosts a FlyViewGeoMap and implements
/// the mapControl contract the Fly View overlays consume (pipState,
/// isSatelliteMap, toCoordinate/fromCoordinate, zoomLevel, ...).
Item {
    id: root

    // mapControl contract
    property Item pipView
    property Item pipState: _pipState
    property var rightPanelWidth
    property var planMasterController
    property bool pipMode: false // true: map is shown in a small pip mode
    property rect viewportRect: Qt.rect(0, 0, width, height)  // Map area the vehicle is kept within
    property var occluders: []                               // Rects within the viewport covered by UI
    property real chromeTopMargin: 0     // Map controls on the right edge start below this
    property real chromeBottomMargin: 0  // Map overlays on the bottom left stay above this
    property string mapName

    // The mapControl contract (center, zoomLevel, ...) is implemented by the map itself, see GeoMapView
    property alias center: geoMapControl.center
    property alias zoomLevel: geoMapControl.zoomLevel
    property alias isSatelliteMap: geoMapControl.isSatelliteMap
    property alias pinchZoomDisabledByVirtualJoysticks: geoMapControl.pinchZoomDisabledByVirtualJoysticks

    /// true: a click on the map gives lookupPicked instead of the guided actions
    property bool lookupPicking: false
    property var _lookupCoordinate: QtPositioning.coordinate()

    // Escape hatch for GeoMap-specific chrome/controls
    readonly property var geoMap: geoMapControl

    /// How long the camera mode and tilt must be unchanged before they are saved. They change
    /// every frame of a gesture or animation; the delay matches the one for the shared map position and zoom.
    readonly property int cameraViewSaveDelayMs: 1000

    // Render with the main view's viewport in either container so the
    // presentation size never changes the camera's visible extent.
    readonly property Item _fullViewport: pipView ? pipView.parent : null

    readonly property var _flyViewSettings: QGroundControl.settingsManager.flyViewSettings

    signal lookupPicked(var coordinate)

    QGCPalette {
        id: mapPalette
    }

    /// Moves the map to a position and marks it. The map does not follow the vehicle until clearLookup.
    function showLookup(coordinate, color, zoomIn) {
        const closeZoom = 13
        if (pipMode && pipView) {
            pipView.showItem1Full()
        }
        _lookupCoordinate = coordinate
        lookupPin.color = color
        geoMapControl.completeCameraAnimations()
        geoMapControl.followSuspended = geoMapControl.canFollowVehicle
        geoMapControl.center = coordinate
        if (zoomIn && geoMapControl.zoomLevel < closeZoom) {
            geoMapControl.zoomLevel = closeZoom
        }
    }

    function clearLookup() {
        if (!_lookupCoordinate.isValid) {
            return
        }
        _lookupCoordinate = QtPositioning.coordinate()
        if (geoMapControl.canFollowVehicle) {
            geoMapControl.followVehicle()
        }
    }

    function _saveCameraView() {
        const camera = geoMapControl.camera
        _flyViewSettings.geoMapCameraMode.rawValue = camera.mode
        _flyViewSettings.geoMapCameraTilt.rawValue = camera.tilt
    }

    function _scheduleCameraViewSave() {
        // Closing disconnects the vehicles, and a vehicle's video going away swaps the map out of PiP:
        // not a view the user chose
        if (!pipMode && !mainWindow._forceClose) {
            cameraViewSaveTimer.restart()
        }
    }

    // Saves a pending change now, at the pose its animations are heading for
    function _flushCameraViewSave() {
        if (cameraViewSaveTimer.running) {
            cameraViewSaveTimer.stop()
            geoMapControl.completeCameraAnimations()
            _saveCameraView()
        }
    }

    onPipModeChanged: {
        if (pipMode) {
            geoMapControl.followSuspended = false
            _flushCameraViewSave()
        }
    }

    // MapFitFunctions contract (FlightMap.setVisibleRegion parity)
    function setVisibleRegion(region) {
        geoMapControl.setVisibleRegion(region)
    }

    function toCoordinate(point, clipToViewPort) {
        const mapPoint = geoMapControl.mapFromItem(root, point)
        return geoMapControl.toCoordinate(mapPoint, clipToViewPort)
    }

    function fromCoordinate(coordinate, clipToViewPort) {
        const mapPoint = geoMapControl.fromCoordinate(coordinate, clipToViewPort)
        if (mapPoint.x === -1 && mapPoint.y === -1) {
            return mapPoint
        }
        return geoMapControl.mapToItem(root, mapPoint)
    }

    Rectangle {
        anchors.fill: parent
        visible: root.pipMode
        color: mapPalette.window
    }

    FlyViewGeoMap {
        id: geoMapControl
        anchors.centerIn: parent
        width: root._fullViewport ? root._fullViewport.width : root.width
        height: root._fullViewport ? root._fullViewport.height : root.height
        scale: width > 0 && height > 0 && root.width > 0 && root.height > 0
               ? Math.min(root.width / width, root.height / height) : 1

        followViewportRect: root.viewportRect
        followOccluders: root.occluders
        hintBottomMargin: {
            const center = root.viewportRect.width / 2
            const tops = root.occluders.filter(r => r.x < center && r.x + r.width > center && r.y > root.viewportRect.height / 2)
                                       .map(r => r.y)
            return tops.length ? root.height - root.viewportRect.y - Math.min(...tops) : 0
        }

        followVehicleIn3D: root._flyViewSettings.followVehicleIn3D.rawValue
        // The heading of the followed vehicle is no view the user chose for the other maps
        sharedHeading: !root.pipMode && !canFollowVehicle
        // The PiP window is too small for free camera panning to be useful
        keepVehicleCentered: root.pipMode || (root._flyViewSettings.keepMapCenteredOnVehicle.rawValue
                                              && !root._lookupCoordinate.isValid)
        followOffscreenVehicle: root.pipMode || !root._lookupCoordinate.isValid

        // Guided-action popup on click.
        // Allowed at any tilt: toCoordinate picks the rendered terrain
        // surface, so the click lands where the user sees it even in 3D.
        onMapClicked: (position) => {
            if (root.pipMode || globals.indicatorDrawerJustClosed) {
                return
            }
            if (root.lookupPicking && !globals.guidedControllerFlyView.guidedUIVisible) {
                const picked = root.toCoordinate(position, false /* clipToViewPort */)
                if (picked.isValid) {
                    root.lookupPicked(picked)
                }
                return
            }
            if (!globals.guidedControllerFlyView.guidedUIVisible &&
                (globals.guidedControllerFlyView.showGotoLocation || globals.guidedControllerFlyView.showOrbit ||
                 globals.guidedControllerFlyView.showROI || globals.guidedControllerFlyView.showSetHome ||
                 globals.guidedControllerFlyView.showSetEstimatorOrigin)) {

                const clickCoord = root.toCoordinate(Qt.point(position.x, position.y), false /* clipToViewPort */)
                if (!clickCoord.isValid) {
                    return
                }
                const windowPosition = root.mapToItem(globals.parent, position.x, position.y)
                const dropPanel = mapClickDropPanelComponent.createObject(mainWindow, { mapClickCoord: clickCoord, clickRect: Qt.rect(windowPosition.x, windowPosition.y, 0, 0) })
                dropPanel.open()
            }
        }

        GeoMapPin {
            id: lookupPin
            objectName: "airspaceLookupPin"
            scene: geoMapControl.scene
            surfaceModel: geoMapControl.surfaceModel
            coordinate: root._lookupCoordinate
            visible: root._lookupCoordinate.isValid
        }
    }

    Component {
        id: mapClickDropPanelComponent

        FlyViewMapClickDropPanel {
            id: dropPanel

            gotoIndicator: geoMapControl.gotoIndicator
            orbitIndicator: geoMapControl.orbitIndicator

            Connections {
                target: mainWindow
                function onDismissMapClickPanel() { dropPanel.close() }
            }
        }
    }

    ObstacleDistanceOverlayMap {
        mapControl: root
        showText: !root.pipMode
    }

    FlyViewGeoMapChrome {
        anchors.fill: parent
        geoMap: geoMapControl
        visible: !root.pipMode
        buttonsTopMargin: root.chromeTopMargin
        overlayBottomMargin: root.chromeBottomMargin
    }

    PipState {
        id: _pipState
        pipView: root.pipView
        isDark: _isFullWindowItemDark
    }

    MapFitFunctions {
        id: mapFitFunctions
        map: root
        usePlannedHomePosition: false
        planMasterController: root.planMasterController
    }

    // Zoom to a mission downloaded from the vehicle
    Connections {
        target: root.planMasterController ? root.planMasterController.missionController : null

        function onNewItemsFromVehicle() {
            const visualItems = root.planMasterController.missionController.visualItems
            if (visualItems && visualItems.count !== 1) {
                mapFitFunctions.fitMapViewportToMissionItems()
                geoMapControl.positionTracker.firstVehiclePositionReceived = true
            }
        }
    }

    Timer {
        id: cameraViewSaveTimer
        interval: root.cameraViewSaveDelayMs
        onTriggered: root._saveCameraView()
    }

    Connections {
        target: geoMapControl.camera

        function onModeChanged() {
            root._scheduleCameraViewSave()
        }

        function onTiltChanged() {
            root._scheduleCameraViewSave()
        }
    }

    Component.onCompleted: {
        // An unknown stored mode falls back to 2D, as in restoreCameraView
        const mode = (_flyViewSettings.geoMapCameraMode.rawValue === GeoMapCamera.Mode3D)
                     ? GeoMapCamera.Mode3D : GeoMapCamera.Mode2D
        geoMapControl.restoreCameraView(mode, QGroundControl.flightMapHeading, _flyViewSettings.geoMapCameraTilt.rawValue)
    }

    Component.onDestruction: _flushCameraViewSave()
}
