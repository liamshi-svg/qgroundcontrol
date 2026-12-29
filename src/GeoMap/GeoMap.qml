/****************************************************************************
 *
 * (c) 2009-2024 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

import QtQuick
import QtQuick3D
import QtQuick3D.Helpers
import QtPositioning

import QGroundControl
import QGroundControl.Controls
import QGroundControl.GeoMap

/// 2D/3D map control: the GeoMap-engine
/// counterpart of FlightMap. Renders the LOD surface patch quadtree with full
/// Google Earth-style camera gestures (pan, orbit, zoom, twist, first-person
/// look) and no view chrome.
Item {
    id: root

    // Keep map item overlays (GeoMapItem) inside the viewport, matching
    // QtLocation Map behavior
    clip: true

    property alias camera: geoCamera

    // Same contract as FlightMap: block pinch-to-zoom while virtual joystick
    // thumbs are down (issue #13450). Left drags are blocked as well: the drag
    // handlers can take the grab over from the joystick pads
    property bool pinchZoomDisabledByVirtualJoysticks: false

    // The default permissions let a gesture take its points over from any item, so a drag that starts on a button,
    // slider or panel above the map moved the map. Items keep what they grabbed; the map markers hand a drag over
    // themselves (see GeoMapMarkerMouseArea)
    readonly property int _gestureGrabPermissions: PointerHandler.CanTakeOverFromHandlersOfDifferentType
                                                   | PointerHandler.ApprovesTakeOverByAnything

    // Same contract as FlightMap: plain left-click/tap (no drag, no modifier)
    // in viewport coordinates; consumers convert via surfaceCoordinateAt
    signal mapClicked(var position)

    // Geographic coordinate of the rendered terrain surface under a screen
    // point (viewport pixels): the pick lands on the visible front surface,
    // so ridges occlude the ground behind them. Works at any tilt, unlike a
    // ground-plane pick which can land kilometers past elevated terrain.
    // Invalid coordinate on a sky pick.
    function surfaceCoordinateAt(screenPos) {
        return patchModel.surfaceCoordinateAtScreenPoint(geoCamera, screenPos,
                                                         geoScene.verticalScale * geoScene.terrainScale)
    }

    // Auto-centering (parity with FlightMap): one-shot GCS/vehicle centering
    // plus vehicle following, all decided by the shared MapPositionTracker
    property alias allowGCSLocationCenter: _positionTracker.allowGCSLocationCenter
    property alias allowVehicleLocationCenter: _positionTracker.allowVehicleLocationCenter
    property alias keepVehicleCentered: _positionTracker.keepVehicleCentered
    property alias positionTracker: _positionTracker
    property bool followVehicleIn3D: false                          ///< true: in 3D the vehicle stays in the middle of the screen, its nose up
    readonly property bool canFollowVehicle: followVehicleIn3D && visible && geoCamera.mode === GeoMapCamera.Mode3D
                                             && _activeVehicleCoordinate.isValid
    property bool followSuspended: false                            ///< The user looks around the map, until followVehicle is called
    readonly property bool followingVehicle: canFollowVehicle && !followSuspended
    property real followDistance: 0                                 ///< From the camera to the followed vehicle
    property rect followViewportRect: Qt.rect(0, 0, width, height)   ///< Map area the followed vehicle is kept within
    property var followOccluders: []                                ///< Rects within the viewport covered by host UI
    property bool followOffscreenVehicle: true                      ///< false: the map is not recentered when the vehicle leaves the viewport
    property bool showGCSLocation: true                             ///< false: the ground station marker is not shown

    // Live SurfaceModel stats for debug overlays
    property alias patchCount: patchModel.patchCount
    property alias pendingCount: patchModel.pendingCount
    property alias maxZoomLevel: patchModel.maxZoomLevel
    property alias modelStats: patchModel.statsText
    property alias perfCapturing: patchModel.capturing

    function startPerfCapture() {
        patchModel.startCapture()
    }

    // Returns the CSV file path (empty on failure)
    function stopPerfCapture() {
        return patchModel.stopCapture()
    }

    readonly property int cameraAnimationMs: 500

    readonly property real _minFollowDistance: 10
    property bool _placingCamera: false     // The camera moves for the following, not to a new view
    property int _warmUpFrames: 3           // Still to draw with a GeoMapShaderWarmUp in them

    readonly property var _activeVehicle: QGroundControl.multiVehicleManager.activeVehicle
    readonly property var _activeVehicleCoordinate: _activeVehicle ? _activeVehicle.coordinate : QtPositioning.coordinate()
    /// Where the active vehicle is drawn: while following, on its way from one reported position to the next
    readonly property var drawnVehicleCoordinate: positionGlide.coordinate

    // Vehicle items render at coordinate.altitude + home terrain bias (see
    // GeoMapVehicleItem): occluder-follow must track that same rendered point or
    // the recenter target is vertically off by the bias under a tilted camera
    readonly property var _trackedVehicleCoordinate: QtPositioning.coordinate(_activeVehicleCoordinate.latitude,
                                                                              _activeVehicleCoordinate.longitude,
                                                                              _activeVehicleCoordinate.altitude + _homeTerrainBias)

    // DEM height minus vehicle-reported AMSL, sampled at home (same math as
    // GeoMapVehicleItem). terrainHeightAt is not a binding dependency, so
    // re-sampled explicitly below as terrain tiles arrive and when home moves.
    property real _homeTerrainBias: 0

    function _updateHomeTerrainBias() {
        if (_activeVehicle && _activeVehicle.homePosition.isValid && !isNaN(_activeVehicle.homePosition.altitude)) {
            _homeTerrainBias = patchModel.terrainDataHeightAt(_activeVehicle.homePosition) - _activeVehicle.homePosition.altitude
        } else {
            _homeTerrainBias = 0
        }
    }

    // Camera heading that shows the vehicle's nose up, the current one if the vehicle doesn't tell its heading
    readonly property real _noseUpHeading: _activeVehicle && !isNaN(_activeVehicle.heading.rawValue)
                                           ? -_activeVehicle.heading.rawValue : geoCamera.heading
    readonly property real _noseUpTurn: ((_noseUpHeading - geoCamera.heading + 900) % 360) - 180
    // Turning redraws the whole map, so the nose has to leave the middle by more than the wind moves it
    readonly property real _minTurn: 3
    property bool _turning: false

    on_NoseUpTurnChanged: {
        if (Math.abs(_noseUpTurn) > _minTurn) {
            _turning = true
        } else if (Math.abs(_noseUpTurn) < 0.2) {
            _turning = false
        }
    }

    // Center for which the vehicle, at its height, is drawn at the screen point. The solve assumes the camera
    // pivot elevation stays put, but the pivot rides the terrain (_updateCenterElevation): re-solve at the
    // elevation the pivot will settle to at the destination
    function _centerForVehicleAt(vehicleCoordinate, screenPoint) {
        const target = geoScene.centerForCoordinateAtScreenPoint(vehicleCoordinate, screenPoint)
        return geoScene.centerForCoordinateAtScreenPoint(vehicleCoordinate, screenPoint,
                                                         patchModel.terrainDataHeightAt(target))
    }

    function followVehicle() {
        completeCameraAnimations()
        followSuspended = false
        _centerFollowedVehicle()
    }

    function _suspendFollowing() {
        followSuspended = canFollowVehicle
    }

    // The camera turns about a point of the ground. That point goes behind the vehicle as seen from the camera, so
    // the camera stays followDistance away from the vehicle however high it flies
    function _centerFollowedVehicle(heading = geoCamera.heading) {
        const position = positionGlide.coordinate
        if (!canFollowVehicle || followSuspended || !position.isValid) {
            return
        }
        const altitude = isNaN(position.altitude) ? 0 : position.altitude + _homeTerrainBias
        const tilt = geoCamera.tilt * Math.PI / 180
        const zScale = geoScene.verticalScale * geoScene.terrainScale
        let ground = patchModel.terrainDataHeightAt(position)
        for (let i = 0; i < 2; i++) {
            const behind = (altitude - ground) * geoScene.terrainScale * Math.tan(tilt)
            ground = patchModel.terrainDataHeightAt(position.atDistanceAndAzimuth(behind, -heading))
        }
        _placingCamera = true
        geoCamera.lookAtPoint(position, altitude * zScale, heading, followDistance, ground * zScale)
        _placingCamera = false
    }

    // Runs a zoom of the camera about a screen point. Following goes on, nearer to or farther from the vehicle
    function _zoomAt(screenPoint, zoom) {
        if (!followingVehicle) {
            zoom(screenPoint)
            return
        }
        const before = geoCamera.distance
        _placingCamera = true
        zoom(Qt.point(width / 2, height / 2))
        _placingCamera = false
        followDistance = Math.max(_minFollowDistance, followDistance * geoCamera.distance / before)
        _centerFollowedVehicle()
    }

    onCanFollowVehicleChanged: {
        if (canFollowVehicle) {
            followDistance = geoCamera.distance
            _centerFollowedVehicle()
        } else {
            if (!followSuspended && _activeVehicleCoordinate.isValid) {
                geoCamera.distance = followDistance
                geoCamera.center = _activeVehicleCoordinate
            }
            followSuspended = false
        }
    }
    on_ActiveVehicleChanged: _updateHomeTerrainBias()

    // A zoom set from elsewhere, or while looking around, is how far from the vehicle to be
    Connections {
        target: geoCamera

        function onDistanceChanged() {
            if (root.canFollowVehicle && !root._placingCamera) {
                root.followDistance = geoCamera.distance
            }
        }
    }

    // Render-statistics overlay (FPS, frame timing, draw calls, texture/mesh
    // memory) for perf work; owned here because it needs the internal View3D
    property bool renderStats: false

    // Terrain displacement factor (see GeoScene.terrainScale)
    property alias terrainScale: geoScene.terrainScale

    // Scene wiring for map items (GeoMapItem consumers)
    readonly property GeoScene scene: geoScene
    readonly property SurfacePatchModel surfaceModel: patchModel

    function analyzeSurface() {
        patchModel.analyzeSurface()
    }

    // Compass reset: animate heading back to north
    function animateHeadingToNorth() {
        _suspendFollowing()
        headingAnimation.stop()
        // Wrap through 360 for the short way home; the setter normalizes the
        // final value back to 0
        headingAnimation.to = (geoCamera.heading > 180) ? 360 : 0
        headingAnimation.start()
    }

    // Show the whole QGeoRectangle at the current heading/tilt
    function fitToRegion(region) {
        completeCameraAnimations()
        geoCamera.fitToRegion(region)
    }

    // LOD checker colors for debug mode (imagery off)
    function _lodColor(centerX, centerY, span, zoomLevel) {
        const parity = (Math.round(centerX / span) + Math.round(centerY / span)) & 1
        return Qt.hsla((zoomLevel * 0.13) % 1.0, 0.5, parity ? 0.45 : 0.6, 1.0)
    }

    // Gestures jump a running mode transition to its end state rather
    // than stranding the pose mid-transition (2D mode locks tilt, so a
    // half-finished 3D->2D tilt could never recover by gesture)
    function completeCameraAnimations() {
        tiltAnimation.complete()
        headingAnimation.complete()
        terrainAnimation.complete()
        // A recenter jumped to its end would fight the starting gesture; drop it
        recenterAnimation.stop()
    }

    // Where each mode settles: 2D is top-down over flat terrain, 3D tilted over displaced terrain
    function _defaultTiltForMode(mode) {
        return (mode === GeoMapCamera.Mode3D) ? geoCamera.default3DTilt : 0
    }

    function _terrainScaleForMode(mode) {
        return (mode === GeoMapCamera.Mode3D) ? 1 : 0
    }

    // Applies a saved mode, heading and tilt at once. The mode transition would
    // replace the saved tilt with the mode's default, so it is cut short here
    function restoreCameraView(mode, heading, tilt) {
        const to3D = mode === GeoMapCamera.Mode3D
        geoCamera.mode = to3D ? GeoMapCamera.Mode3D : GeoMapCamera.Mode2D
        tiltAnimation.stop()
        headingAnimation.stop()
        terrainAnimation.stop()
        geoCamera.heading = heading
        geoCamera.tilt = to3D ? tilt : _defaultTiltForMode(geoCamera.mode)
        geoScene.terrainScale = _terrainScaleForMode(geoCamera.mode)
    }

    // Keep the camera's look-at point riding the terrain data, not the drawn
    // mesh: the pivot feeds LOD selection, so following patch churn would loop.
    // Without this the orbit center stays at z=0 and a close-zoom 2D->3D switch
    // over high terrain puts the camera under the mesh (blank view)
    function _updateCenterElevation() {
        geoCamera.centerElevation = patchModel.terrainDataHeightAt(geoCamera.center)
                                    * geoScene.verticalScale * geoScene.terrainScale
    }

    // Scene-space z of the rendered surface under a screen point, so gestures
    // anchor to the terrain the user actually clicked instead of the z=0
    // plane far beneath it. Sample at the ground-plane hit, then refine once
    // at that elevation (same two-step solve as onRecenterVehicleTo).
    function _surfaceZAt(screenPos) {
        const coord = geoCamera.coordinateAtScreenPoint(screenPos)
        if (!coord.isValid) {
            return 0
        }
        const zScale = geoScene.verticalScale * geoScene.terrainScale
        const z = patchModel.terrainHeightAt(coord) * zScale
        const refined = geoCamera.coordinateAtScreenPoint(screenPos, z)
        return refined.isValid ? (patchModel.terrainHeightAt(refined) * zScale) : z
    }

    GeoMapCamera {
        id: geoCamera
        objectName: "geoMapCamera"
        viewportSize: Qt.size(root.width, root.height)
        sceneOrigin: geoScene.sceneOrigin
        // Startup pose: overhead view of a land area with terrain relief so
        // imagery and elevation are visually verifiable (home-position
        // integration comes later). Until this center applies, the camera is
        // unpositioned and SurfaceModel builds nothing (see
        // GeoMapCamera::isPositioned), so the null-island default pose never
        // triggers doomed terrain fetches at (0,0).
        center: QtPositioning.coordinate(47.6329078, -122.0876875)
    }

    GeoScene {
        id: geoScene
        objectName: "geoMapScene"
        camera: geoCamera
        content3D: mapContent3D
    }

    SurfacePatchModel {
        id: patchModel
        objectName: "geoMapPatchModel"
        scene: geoScene
        terrain: true
        statsEnabled: root.renderStats
        // Drape the map imagery the rest of QGC uses (empty disables imagery)
        mapType: QGroundControl.settingsManager.flightMapSettings.mapProvider.rawValue
                 + " " + QGroundControl.settingsManager.flightMapSettings.mapType.rawValue
    }

    MapPositionTracker {
        id: _positionTracker

        gcsPosition: QGroundControl.positionManager.gcsPosition
        vehicleCoordinate: root._activeVehicleCoordinate
        centerGCSWhenVehicleValid: QGroundControl.settingsManager.flyViewSettings.keepMapCenteredOnVehicle.rawValue
        userInteracting: panHandler.active || orbitHandler.active || shiftOrbitHandler.active
                         || lookHandler.active || metaLookHandler.active || pinchHandler.active
        animating: recenterAnimation.running

        onCenterMap: (coordinate, firstPosition) => {
            // Following in 3D centers by itself, and not at all while the user looks around
            if (root.canFollowVehicle && !firstPosition) {
                return
            }
            recenterAnimation.stop()
            geoCamera.center = coordinate
            if (firstPosition) {
                geoCamera.distance = geoCamera.distanceForZoomLevel(QGroundControl.flightMapInitialZoom)
                root.followDistance = geoCamera.distance
            }
            root._centerFollowedVehicle()
        }

        onRecenterVehicleTo: (screenPoint) => {
            recenterAnimation.stop()
            recenterAnimation.from = geoCamera.center
            recenterAnimation.to = root._centerForVehicleAt(root._trackedVehicleCoordinate, screenPoint)
            recenterAnimation.start()
        }
    }

    GeoMapPositionGlide {
        id: positionGlide

        target: root._activeVehicleCoordinate
        enabled: root.followingVehicle
        onCoordinateChanged: {
            if (!followAnimation.advancing) {
                root._centerFollowedVehicle()
            }
        }
    }

    // Moves and turns the followed view smoothly although position and heading arrive in steps. Stands still in
    // between, as a running frame animation redraws the whole map
    FrameAnimation {
        id: followAnimation

        readonly property real turnSeconds: 0.3
        property bool advancing: false

        running: root.followingVehicle
                 && (tiltAnimation.running || terrainAnimation.running || root._turning || positionGlide.gliding)
        onTriggered: {
            advancing = true
            positionGlide.advance(frameTime)
            advancing = false
            const turn = root._turning ? root._noseUpTurn * (1 - Math.exp(-frameTime / turnSeconds)) : 0
            root._centerFollowedVehicle(geoCamera.heading + turn)
        }
    }

    Timer {
        interval: 500
        running: root.visible && root.followOffscreenVehicle && !root.canFollowVehicle
        repeat: true
        onTriggered: {
            const screenPos = geoScene.screenPositionFor(root._trackedVehicleCoordinate)
            // Unprojectable (behind camera) counts as off-screen: recenter
            const vehiclePoint = (screenPos === undefined) ? Qt.point(-1, -1) : screenPos
            _positionTracker.evaluateOccluderFollow(vehiclePoint, root.followViewportRect, root.followOccluders)
        }
    }

    View3D {
        id: viewport
        objectName: "geoMapViewport"
        anchors.fill: parent

        environment: SceneEnvironment {
            clearColor: "#1a2028"
            backgroundMode: SceneEnvironment.Color
            // Distance haze toward the background color hides the far-field
            // LOD rings at the patch range edge
            fog: Fog {
                enabled: true
                color: "#1a2028"
                depthEnabled: true
                depthNear: 10 * geoCamera.distance
                depthFar: (patchModel.maxRangeMultiplier + 1) * geoCamera.distance
            }
        }

        DirectionalLight {
            eulerRotation.x: -60
            ambientColor: Qt.rgba(0.4, 0.4, 0.4, 1.0)
        }

        // Scene camera fully driven by the GeoMapCamera pose. Clip planes
        // scale with distance so the surface stays visible from close-up
        // through whole-earth views.
        PerspectiveCamera {
            id: sceneCamera
            objectName: "geoMapSceneCamera"
            position: geoCamera.scenePosition
            rotation: geoCamera.sceneRotation
            fieldOfView: geoCamera.verticalFieldOfView
            clipNear: geoCamera.clipNear
            // Ray length to the farthest retained ground point is at most
            // maxRange + camera height <= (maxRangeMultiplier + 1) * distance
            clipFar: Math.max(100000, geoCamera.distance * (patchModel.maxRangeMultiplier + 1))

            Loader3D {
                objectName: "geoMapShaderWarmUp"
                active: root._warmUpFrames > 0
                sourceComponent: GeoMapShaderWarmUp { clipNear: geoCamera.clipNear }
            }
        }

        // One surface patch per active SurfaceModel entry: draped tile
        // imagery once delivered, LOD-colored fallback while loading.
        // The shared z-scale converts true-meter heights into mercator scene
        // units (verticalScale) and animates terrain flat<->full during the
        // 2D/3D mode transition (terrainScale) without geometry rebuilds:
        // one binding here instead of one per delegate (delegate creation
        // cost dominates patch churn, and transitions re-evaluated it N
        // times per frame). Never exactly 0: a singular scale breaks the
        // normal matrix.
        Node {
            scale: Qt.vector3d(1, 1, Math.max(0.0001, geoScene.terrainScale * geoScene.verticalScale))

            Repeater3D {
                model: patchModel
                delegate: Model {
                    id: patchDelegate
                    objectName: "geoMapPatchDelegate"
                    required property real centerX
                    required property real centerY
                    required property real span
                    required property int zoomLevel
                    required property var heights
                    required property bool covered
                    required property var edgeLodDeltas
                    required property var tileImage
                    required property bool hasTileImage

                    // A covered pending patch stays hidden: its empty flat grid
                    // would z-fight the retained retiring cover
                    visible: !covered
                    position: Qt.vector3d(centerX, centerY, 0)
                    geometry: PatchGeometry {
                        gridSize: patchModel.gridSize
                        span: patchDelegate.span
                        heights: patchDelegate.heights
                        edgeLodDeltas: patchDelegate.edgeLodDeltas
                    }

                    Texture {
                        id: patchTexture
                        // Clamp: default Repeat wrap bleeds opposite-edge texels
                        // at UV 0/1, drawing 1-px seams on every patch border
                        tilingModeHorizontal: Texture.ClampToEdge
                        tilingModeVertical: Texture.ClampToEdge
                        textureData: PatchTextureData {
                            image: patchDelegate.tileImage
                        }
                    }

                    materials: [
                        DefaultMaterial {
                            cullMode: Material.NoCulling
                            // Unlit: tiles carry their own shading, and lighting
                            // would show the per-patch normal seams
                            lighting: DefaultMaterial.NoLighting
                            diffuseMap: patchDelegate.hasTileImage ? patchTexture : null
                            // Loading fallback: quiet neutral when imagery is on
                            // (LOD flash on zoom); LOD checker colors in debug mode
                            diffuseColor: patchDelegate.hasTileImage
                                          ? "white"
                                          : (patchModel.mapType !== ""
                                             ? "#3a4048"
                                             : root._lodColor(patchDelegate.centerX, patchDelegate.centerY,
                                                              patchDelegate.span, patchDelegate.zoomLevel))
                        }
                    ]
                }
            }
        }

        // Map item 3D content (GeoMapItem delegate3D instances). Sibling of
        // the terrain node: items pre-scale their own z, and the terrain
        // z-scale would squash models during the 2D/3D transition.
        Node {
            id: mapContent3D
        }

        // Gestures (Google Earth semantics): the ground point under the cursor
        // at gesture start stays under the cursor throughout. Any gesture
        // completes a running mode/compass animation to its end state so
        // the two never fight over the same pose properties.
        DragHandler {
            id: panHandler
            target: null
            grabPermissions: root._gestureGrabPermissions
            enabled: !root.pinchZoomDisabledByVirtualJoysticks
            acceptedButtons: Qt.LeftButton
            // Plain drag only: Shift/Ctrl+left-drag are the orbit/look gestures below
            acceptedModifiers: Qt.NoModifier
            onActiveChanged: {
                if (active) {
                    root.completeCameraAnimations()
                    root._suspendFollowing()
                    // Anchor at the current position, not pressPosition: after a
                    // two-finger pinch drops to one finger this handler re-activates
                    // with a stale pressPosition, and anchoring there jumps the map.
                    geoCamera.beginPan(centroid.position, root._surfaceZAt(centroid.position))
                }
            }
            onCentroidChanged: {
                if (active) {
                    geoCamera.panTo(centroid.position)
                }
            }
        }

        // Right/middle-drag orbits about the pressed ground point: full width =
        // 360 deg heading, full height = 180 deg tilt.
        // Mouse/touchpad only: acceptedButtons doesn't filter touch points, so
        // without acceptedDevices this handler steals single-finger drags from
        // panHandler on touchscreens (touch orbits via PinchHandler twist instead).
        // TouchPad keeps trackpad secondary-click drag working.
        DragHandler {
            id: orbitHandler
            target: null
            grabPermissions: root._gestureGrabPermissions
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            acceptedButtons: Qt.RightButton | Qt.MiddleButton
            // Unmodified only: macOS synthesizes Ctrl+left-click as a right-click
            // (carrying MetaModifier), which must fall through to metaLookHandler
            acceptedModifiers: Qt.NoModifier
            onActiveChanged: {
                if (active) {
                    root.completeCameraAnimations()
                    root._suspendFollowing()
                    geoCamera.beginOrbit(centroid.pressPosition, root._surfaceZAt(centroid.pressPosition))
                    // Apply motion accumulated before activation: a short drag
                    // can activate and release with no further centroid change
                    geoCamera.orbitTo(centroid.position)
                }
            }
            onCentroidChanged: {
                if (active) {
                    geoCamera.orbitTo(centroid.position)
                }
            }
        }

        WheelHandler {
            target: null
            // Default acceptedDevices=Mouse drops trackpad scroll (and mouse
            // wheel on Wayland/xcb, which misreport as TouchPad) — see the
            // FlightMap WheelHandler comment for the full platform rundown
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: (event) => {
                root.completeCameraAnimations()
                root._zoomAt(point.position, (screenPoint) => geoCamera.zoom(event.angleDelta.y, screenPoint))
            }
        }

        // Shift+left-drag orbits about the pressed ground point, same as
        // right/middle-drag (keyboard-modifier alternative for one-button mice)
        DragHandler {
            id: shiftOrbitHandler
            target: null
            grabPermissions: root._gestureGrabPermissions
            enabled: !root.pinchZoomDisabledByVirtualJoysticks
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            acceptedButtons: Qt.LeftButton
            acceptedModifiers: Qt.ShiftModifier
            onActiveChanged: {
                if (active) {
                    root.completeCameraAnimations()
                    root._suspendFollowing()
                    geoCamera.beginOrbit(centroid.pressPosition, root._surfaceZAt(centroid.pressPosition))
                    // Apply motion accumulated before activation (see orbitHandler)
                    geoCamera.orbitTo(centroid.position)
                }
            }
            onCentroidChanged: {
                if (active) {
                    geoCamera.orbitTo(centroid.position)
                }
            }
        }

        // Ctrl+left-drag is first-person look: the camera stays put and the
        // view rotates, like turning your head (Google Earth Ctrl+drag).
        // Drag toward where you want to look.
        DragHandler {
            id: lookHandler
            target: null
            grabPermissions: root._gestureGrabPermissions
            enabled: !root.pinchZoomDisabledByVirtualJoysticks
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            acceptedButtons: Qt.LeftButton
            acceptedModifiers: Qt.ControlModifier
            onActiveChanged: {
                if (active) {
                    root.completeCameraAnimations()
                    root._suspendFollowing()
                    geoCamera.beginLook(centroid.pressPosition)
                    // Apply motion accumulated before activation (see orbitHandler)
                    geoCamera.lookTo(centroid.position)
                }
            }
            onCentroidChanged: {
                if (active) {
                    geoCamera.lookTo(centroid.position)
                }
            }
        }

        // macOS delivers the physical Ctrl key as Qt.MetaModifier (Qt swaps
        // Ctrl/Cmd), so accept it too: Ctrl+drag looks on every platform
        // (and Cmd+drag still works via lookHandler, matching Google Earth).
        // RightButton included because macOS synthesizes Ctrl+left-click as a
        // right-click, so that's the button this drag actually arrives on.
        DragHandler {
            id: metaLookHandler
            target: null
            grabPermissions: root._gestureGrabPermissions
            enabled: Qt.platform.os === "osx"
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            acceptedModifiers: Qt.MetaModifier
            onActiveChanged: {
                if (active) {
                    root.completeCameraAnimations()
                    root._suspendFollowing()
                    geoCamera.beginLook(centroid.pressPosition)
                    // Apply motion accumulated before activation (see orbitHandler)
                    geoCamera.lookTo(centroid.position)
                }
            }
            onCentroidChanged: {
                if (active) {
                    geoCamera.lookTo(centroid.position)
                }
            }
        }

        // Pinch zooms about the centroid; two-finger twist rotates around it
        // (handler rotation is positive clockwise on screen; heading follows
        // so the world tracks the fingers)
        PinchHandler {
            id: pinchHandler
            target: null
            grabPermissions: root._gestureGrabPermissions
            enabled: !root.pinchZoomDisabledByVirtualJoysticks
            onActiveChanged: {
                if (active) {
                    root.completeCameraAnimations()
                }
            }
            onScaleChanged: (delta) => {
                root._zoomAt(centroid.position, (screenPoint) => geoCamera.zoomBy(1 / delta, screenPoint))
            }
            onRotationChanged: (delta) => {
                // The nose gives the direction while following
                if (!root.followingVehicle) {
                    geoCamera.rotateBy(delta, centroid.position)
                }
            }
        }

        // Plain click/tap: the default DragThreshold gesture policy means any
        // pan drag cancels the tap, so this never fires during camera gestures
        TapHandler {
            acceptedButtons: Qt.LeftButton
            acceptedModifiers: Qt.NoModifier
            onTapped: (eventPoint, button) => root.mapClicked(eventPoint.position)
        }
    }

    // Pivot ring (Google Earth-style): marks the ground point an orbit drag
    // rotates about, visible only while the drag is active. The pivot stays
    // pinned to its press position on screen, so the ring never moves.
    Rectangle {
        id: orbitPivotIndicator
        objectName: "geoMapOrbitPivotIndicator"

        readonly property point _pivot: orbitHandler.active ? orbitHandler.centroid.pressPosition
                                                            : shiftOrbitHandler.centroid.pressPosition

        visible: orbitHandler.active || shiftOrbitHandler.active
        x: _pivot.x - (width / 2)
        y: _pivot.y - (height / 2)
        width: ScreenTools.defaultFontPixelHeight * 1.5
        height: width
        radius: width / 2
        color: "transparent"
        // Dark halo keeps the white ring visible over light imagery
        border.color: Qt.rgba(0, 0, 0, 0.4)
        border.width: (ScreenTools.defaultFontPixelHeight / 8) + 2

        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: width / 2
            color: "transparent"
            border.color: "white"
            border.width: ScreenTools.defaultFontPixelHeight / 8
        }

        Rectangle {
            anchors.centerIn: parent
            width: ScreenTools.defaultFontPixelHeight / 4
            height: width
            radius: width / 2
            color: "white"
        }
    }

    /// Ground station location (parity with the FlightMap marker)
    GeoMapItem {
        id: gcsIndicator

        scene: geoScene
        surfaceModel: patchModel
        coordinate: gcsIndicator._gcsPosition
        anchorPoint: Qt.point(gcsMarker.width / 2, gcsMarker.height / 2)
        width: gcsMarker.width
        height: gcsMarker.height
        visible: root.showGCSLocation && gcsIndicator._gcsPosition.isValid

        readonly property var _gcsPosition: QGroundControl.positionManager.gcsLastKnownPosition

        GcsMapMarker {
            id: gcsMarker
            heading: QGroundControl.positionManager.gcsHeading
            // Camera heading rotates map north on screen; the arrow follows
            rotationOffset: geoCamera.heading
            stale: QGroundControl.positionManager.gcsPositionStale
        }
    }

    DebugView {
        objectName: "geoMapRenderStats"
        anchors.left: parent.left
        anchors.top: parent.top
        source: viewport
        visible: root.renderStats
        resourceDetailsVisible: true
    }

    NumberAnimation {
        id: tiltAnimation
        target: geoCamera
        property: "tilt"
        duration: root.cameraAnimationMs
        easing.type: Easing.InOutQuad
    }

    NumberAnimation {
        id: headingAnimation
        target: geoCamera
        property: "heading"
        duration: root.cameraAnimationMs
        easing.type: Easing.InOutQuad
    }

    NumberAnimation {
        id: terrainAnimation
        target: geoScene
        property: "terrainScale"
        duration: root.cameraAnimationMs
        easing.type: Easing.InOutQuad
    }

    CoordinateAnimation {
        id: recenterAnimation
        target: geoCamera
        property: "center"
        duration: 1000
        easing.type: Easing.InOutQuad
    }

    // Single transition path for every mode writer (button, goTo2D/3D,
    // C++): mode changes always animate tilt and terrain to the mode's
    // targets, so camera state and terrain displacement cannot desync
    Connections {
        target: geoCamera
        function onModeChanged() {
            tiltAnimation.stop()
            tiltAnimation.to = root._defaultTiltForMode(geoCamera.mode)
            tiltAnimation.start()
            terrainAnimation.stop()
            terrainAnimation.to = root._terrainScaleForMode(geoCamera.mode)
            terrainAnimation.start()
        }
        function onCenterChanged() {
            if (!root._placingCamera) {
                root._updateCenterElevation()
            }
        }
    }

    Connections {
        target: patchModel
        function onTerrainDataChanged() {
            root._updateCenterElevation()
            root._updateHomeTerrainBias()
        }
    }

    Connections {
        target: geoScene
        function onTerrainScaleChanged() {
            root._updateCenterElevation()
        }
        // verticalScale depends on the scene origin
        function onSceneOriginChanged() {
            root._updateCenterElevation()
        }
    }

    Connections {
        target: root._activeVehicle
        function onHomePositionChanged() {
            root._updateHomeTerrainBias()
        }
    }

    Connections {
        target: root.Window.window
        enabled: root._warmUpFrames > 0 && root.visible && root.width > 0 && root.height > 0

        function onFrameSwapped() {
            root._warmUpFrames--
        }
    }
}
