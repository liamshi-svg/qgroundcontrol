import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import QtLocation
import QtPositioning
import QtQuick.Window
import QtQml.Models

import QGroundControl
import QGroundControl.Controls
import QGroundControl.FlyView
import QGroundControl.FlightMap
import QGroundControl.GeoMap
import QGroundControl.Viewer3D

// This is the ui overlay layer for the widgets/tools for Fly View
Item {
    id: _root

    property rect   pipViewRect:            Qt.rect(0, height, 0, 0)
    property var    occluders:              _occluders
    property var    mapControl
    property var    viewer3DCameraController
    property bool   videoFirst:             false   ///< Values at the bottom center and buttons at the thumbs
    property real   fullWidth:              width   ///< Also while a value slider takes some of it
    property bool   videoIsMain:            false
    property bool   clean:                  false   ///< Only what the pilot has to see over the video

    readonly property alias confirmSlot:    confirmPanel.slot
    readonly property bool  sticksShown:    virtualJoystickMultiTouch.visible

    // 9 mm, what a thumb hits reliably, unless that takes too much of a small window
    readonly property real _touchSize:      Math.max(ScreenTools.minTouchPixels, Math.min(9 * ScreenTools.realPixelDensity, height * 0.15))

    property var    _activeVehicle:         QGroundControl.multiVehicleManager.activeVehicle
    property var    _planMasterController:  globals.planMasterControllerFlyView
    property var    _missionController:     _planMasterController.missionController
    property var    _geoFenceController:    _planMasterController.geoFenceController
    property var    _rallyPointController:  _planMasterController.rallyPointController
    property var    _guidedController:      globals.guidedControllerFlyView
    property real   _margins:               ScreenTools.defaultFontPixelWidth / 2
    property real   _toolsMargin:           ScreenTools.defaultFontPixelWidth * 0.75
    property real   _rightPanelWidth:       ScreenTools.defaultFontPixelWidth * 30
    property bool   _layoutSpacing:         ScreenTools.defaultFontPixelWidth
    property bool   _showSingleVehicleUI:   true

    FlyViewOccluders {
        id:         _occluders
        pipView:    pipViewRect
        toolStrip:  toolStrip.visible ? Qt.rect(toolStrip.x, toolStrip.y, toolStrip.width, toolStrip.height) : Qt.rect(0, 0, 0, 0)
        mapScale:   mapScaleRow.coversMap ? Qt.rect(mapScaleRow.x, mapScaleRow.y, mapScaleRow.width, mapScaleRow.height) : Qt.rect(mapScaleRow.x, mapScaleRow.y, 0, 0)
        topRight: {
            const panel = topRightPanel
            const column = topRightColumnLayout
            if (panel.visible) {
                return Qt.rect(panel.x, panel.y, _root.width - panel.x, Math.max(panel.height, column.height))
            }
            const gripper = gripperPanel
            if (gripper.visible) {
                return Qt.rect(gripper.x, column.y, column.x + column.width - gripper.x, Math.max(gripper.height, column.height))
            }
            return Qt.rect(column.x, column.y, column.width, column.height)
        }
        bottomRight: {
            if (_root.videoFirst) {
                const actionsAtBottom = flightActions.visible && !_root.sticksShown
                const top = actionsAtBottom ? Math.min(flightCluster.y, flightActions.y) : flightCluster.y
                const right = actionsAtBottom ? _root.width : flightCluster.x + flightCluster.width
                return Qt.rect(flightCluster.x, top, right - flightCluster.x, _root.height - top)
            }
            const row = bottomRightRowLayout
            const radar = obstacleRadar
            if (!row.visible && !radar.visible) {
                return Qt.rect(_root.width, _root.height, 0, 0)
            }
            const left = Math.min(row.visible ? row.x : _root.width, radar.visible ? radar.x : _root.width)
            const top = Math.min(row.visible ? row.y : _root.height, radar.visible ? radar.y : _root.height)
            return Qt.rect(left, top, _root.width - left, _root.height - top)
        }
        // The loader spans the full width but only the stick pads at each end cover the map
        virtualJoystickLeft: {
            const vj = virtualJoystickMultiTouch
            return vj.visible ? Qt.rect(vj.x, vj.y, vj.height, vj.height) : Qt.rect(0, _root.height, 0, 0)
        }
        virtualJoystickRight: {
            const vj = virtualJoystickMultiTouch
            return vj.visible ? Qt.rect(vj.x + vj.width - vj.height, vj.y, vj.height, vj.height) : Qt.rect(_root.width, _root.height, 0, 0)
        }
    }

    FlyViewTopRightPanel {
        id:                     topRightPanel
        anchors.top:            parent.top
        anchors.topMargin:      topRightColumnLayout.anchors.topMargin
        anchors.right:          gripperPanel.left
        anchors.rightMargin:    gripperPanel.width + topRightColumnLayout.width > 0 ? _toolsMargin : 0
        // Ends above the sticks, which only make way for the camera panel
        maximumHeight:          (virtualJoystickMultiTouch.visible ? virtualJoystickMultiTouch.y : videoFirst ? flightActions.y : bottomRightRowLayout.y) - _toolsMargin - anchors.topMargin
    }

    FlyViewTopRightColumnLayout {
        id:                 topRightColumnLayout
        showCamera:         !videoFirst || (cameraColumn.visible && cameraColumn.expanded)
        objectName:         "flyViewTopRightColumnLayout"
        anchors.top:        parent.top
        anchors.topMargin:  videoFirst && sticksShown ? flightActions.height + _toolsMargin : 0
        anchors.right:      parent.right
        anchors.rightMargin: videoFirst && cameraColumn.visible ? cameraColumn.width + _toolsMargin : 0
        spacing:            _layoutSpacing
    }

    FlyViewBottomRightRowLayout {
        id:                 bottomRightRowLayout
        objectName:         "flyViewBottomRightRowLayout"
        visible:            !videoFirst
        anchors.bottom:     parent.bottom
        anchors.right:      parent.right
        spacing:            _layoutSpacing
    }

    // In the middle whatever the instruments beside it take, and left of them on a narrow screen
    ObstacleRadar {
        id: obstacleRadar

        anchors.bottom: parent.bottom
        x: Math.min((parent.width - width) / 2, bottomRightRowLayout.x - width - _toolsMargin)
        z: QGroundControl.zOrderWidgets
        vehicle: _activeVehicle
        shown: !videoFirst
    }

    FlyViewFlightCluster {
        id: flightCluster

        readonly property bool _pipAtBottom: pipViewRect.width > 0 && !sticksShown
        readonly property real _left: {
            if (sticksShown) {
                return virtualJoystickMultiTouch.x + virtualJoystickMultiTouch.height + _toolsMargin
            }
            return _pipAtBottom ? pipViewRect.x + pipViewRect.width + _toolsMargin : 0
        }
        readonly property real _right: {
            if (sticksShown) {
                return virtualJoystickMultiTouch.x + virtualJoystickMultiTouch.width - virtualJoystickMultiTouch.height - _toolsMargin
            }
            return flightActions.visible ? flightActions.x - _toolsMargin : _root.width
        }
        readonly property real _fit: Math.min(1, (_right - _left) / fullWidth)

        anchors.bottom: parent.bottom
        x: Math.max(_left, Math.min((_root.width - width) / 2, _right - width))
        z: QGroundControl.zOrderWidgets
        fit: Math.max(0.6, _fit)
        vehicle: _activeVehicle
        visible: videoFirst
    }

    FlyViewFlightActions {
        id: flightActions
        anchors.right: parent.right
        y: sticksShown ? 0 : parent.height - height
        z: QGroundControl.zOrderWidgets
        guidedController: _guidedController
        buttonSize: _touchSize
        shown: videoFirst
    }

    FlyViewCameraColumn {
        id: cameraColumn
        anchors.right: parent.right
        y: sticksShown ? flightActions.height + _toolsMargin : 0
        z: QGroundControl.zOrderWidgets
        buttonSize: _touchSize
        maximumHeight: (sticksShown ? virtualJoystickMultiTouch.y : flightActions.y) - y - _toolsMargin
        cameraControls: videoIsMain
        visible: videoFirst && !clean && available
    }

    FlyViewGripperPanel {
        id: gripperPanel
        anchors.top: topRightColumnLayout.top
        anchors.right: topRightColumnLayout.left
        anchors.rightMargin: visible && topRightColumnLayout.width > 0 ? _toolsMargin : 0
        z: QGroundControl.zOrderWidgets
        buttonSize: _touchSize
        visible: cameraColumn.visible && cameraColumn.expanded && cameraColumn.hasGripper
        onActionSent: cameraColumn.expanded = false
    }

    ObstacleNearBanner {
        id: obstacleNearBanner

        /// Other banners start below
        readonly property real bottomEdge: y + (visible ? height + _toolsMargin : 0)

        anchors.horizontalCenter: parent.horizontalCenter
        y: airspaceLookup.bannerTop
        z: QGroundControl.zOrderTopMost
        vehicle: _activeVehicle
        shown: videoFirst
    }

    FlyViewConfirmPanel {
        id: confirmPanel
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: flightCluster.top
        anchors.bottomMargin: _toolsMargin
        z: QGroundControl.zOrderTopMost
        guidedController: _guidedController
        buttonSize: _touchSize
    }

    FlyViewMissionCompleteDialog {
        missionController:      _missionController
        geoFenceController:     _geoFenceController
        rallyPointController:   _rallyPointController
    }

    // Prevent the map's PinchHandler from stealing touch grabs from the joystick pads (issue #13450)
    Binding {
        target:   mapControl
        property: "pinchZoomDisabledByVirtualJoysticks"
        value:    virtualJoystickMultiTouch.visible && virtualJoystickMultiTouch.item && virtualJoystickMultiTouch.item.stickActive
    }

    //-- Virtual Joystick
    Loader {
        id:                         virtualJoystickMultiTouch
        z:                          QGroundControl.zOrderTopMost + 1
        // A change of the width centers the sticks, also one that is held
        width:                      videoFirst ? fullWidth : parent.width - anchors.leftMargin - _rightMargin
        height:                     Math.min(parent.height * (videoFirst ? 0.34 : 0.25), ScreenTools.defaultFontPixelWidth * 16)
        visible:                    _virtualJoystickEnabled && !QGroundControl.videoManager.fullScreen && !(_activeVehicle ? _activeVehicle.usingHighLatencyLink : false)
        anchors.bottom:             parent.bottom
        anchors.bottomMargin:       videoFirst ? 0 : bottomLoaderMargin
        anchors.left:               parent.left
        anchors.leftMargin:         videoFirst ? 0 : ( y > toolStrip.y + toolStrip.height ? toolStrip.width / 2 : toolStrip.width * 1.05 + toolStrip.x)
        source:                     "qrc:/qml/QGroundControl/FlyView/VirtualJoystick.qml"
        active:                     _virtualJoystickEnabled && !(_activeVehicle ? _activeVehicle.usingHighLatencyLink : false)

        property bool autoCenterThrottle:      QGroundControl.settingsManager.appSettings.virtualJoystickAutoCenterThrottle.rawValue
        property bool leftHandedMode:          QGroundControl.settingsManager.appSettings.virtualJoystickLeftHandedMode.rawValue
        property bool _virtualJoystickEnabled: QGroundControl.settingsManager.appSettings.virtualJoystick.rawValue
        property var  _pipViewMargin:          pipViewRect.height > 0 ? _root.height - pipViewRect.y + ScreenTools.defaultFontPixelHeight * 2 :
                                               bottomRightRowLayout.height + ScreenTools.defaultFontPixelHeight * 1.5

        property var  bottomLoaderMargin:      _pipViewMargin >= parent.height / 2 ? parent.height / 2 : _pipViewMargin

        // Beside the camera panel if that reaches down to the sticks, but within the right half of the view
        property real _rightMargin:         0
        property real _clearRightMargin: {
            if (videoFirst) {
                return 0
            }
            const panel = topRightColumnLayout
            if (!panel.visible || panel.width <= 0 || y > panel.y + panel.height) {
                return toolStrip.width / 2
            }
            return Math.max(toolStrip.width / 2,
                            Math.min(_root.width - panel.x + _toolsMargin, _root.width / 2 - height - anchors.leftMargin))
        }

        property real rootWidth:            videoFirst ? fullWidth : _root.width
        property var  itemX:                virtualJoystickMultiTouch.x   // real X on screen

        onRootWidthChanged: virtualJoystickMultiTouch.status == Loader.Ready && visible ? virtualJoystickMultiTouch.item.uiTotalWidth = rootWidth : undefined
        onItemXChanged:     virtualJoystickMultiTouch.status == Loader.Ready && visible ? virtualJoystickMultiTouch.item.uiRealX = itemX : undefined

        //Loader status logic
        onLoaded: {
            if (virtualJoystickMultiTouch.visible) {
                virtualJoystickMultiTouch.item.calibration = true
                virtualJoystickMultiTouch.item.uiTotalWidth = rootWidth
                virtualJoystickMultiTouch.item.uiRealX = itemX
            } else {
                virtualJoystickMultiTouch.item.calibration = false
            }
        }
    }

    // A stick must not move away from the thumb that holds it
    Binding {
        target:      virtualJoystickMultiTouch
        property:    "_rightMargin"
        value:       virtualJoystickMultiTouch._clearRightMargin
        when:        !(virtualJoystickMultiTouch.item && virtualJoystickMultiTouch.item.stickActive)
        restoreMode: Binding.RestoreNone
    }

    FlyViewToolStrip {
        id:                     toolStrip
        anchors.left:           parent.left
        anchors.top:            parent.top
        z:                      QGroundControl.zOrderWidgets
        maxHeight:              pipViewRect.y - y - _toolsMargin
        visible:                !videoFirst && !QGroundControl.videoManager.fullScreen
    }

    // Right of the tool strip and above the PiP view and the stick pad, whatever their size on this screen
    GimbalPitchButtons {
        id:     gimbalPitchButtons
        x: {
            if (videoFirst) {
                const besidePip = sticksShown && pipViewRect.width > 0 ? pipViewRect.x + pipViewRect.width + _toolsMargin : 0
                return Math.max(besidePip, _besideSpeedBar)
            }
            return Math.max(toolStrip.visible ? toolStrip.x + toolStrip.width + _toolsMargin : _toolsMargin, _besideSpeedBar)
        }
        readonly property real _besideSpeedBar: cruiseSpeedBar.visible && cruiseSpeedBar.atEdge
                                                ? cruiseSpeedBar._edgeX + cruiseSpeedBar.width + _toolsMargin : 0

        minimumButtonSize: videoFirst ? _touchSize : 0
        wanted: videoFirst || QGroundControl.settingsManager.gimbalControllerSettings.showPitchButtons.rawValue
        z:      QGroundControl.zOrderWidgets
        // The drop panel of the tool strip opens at the same place, and a click beside it only closes it
        placed: !!mapControl && mapControl.pipState.state !== mapControl.pipState.fullState && !toolStrip.dropPanelVisible && !clean

        function _topOfOccluder(rect) {
            return rect.width > 0 && rect.x < x + width && rect.x + rect.width > x ? rect.y : _root.height
        }

        readonly property real _freeHeight: Math.min(_topOfOccluder(_occluders.pipView),
                                                     _topOfOccluder(_occluders.virtualJoystickLeft),
                                                     _topOfOccluder(_occluders.virtualJoystickRight)) - _toolsMargin * 2
        readonly property bool _wantCompact: _freeHeight < fullHeight
        readonly property real _wantY: _toolsMargin + Math.max(0, (_freeHeight - (_wantCompact ? compactHeight : fullHeight)) / 2)
    }

    // Stays put while a button is held, as a stick does
    Binding {
        target:         gimbalPitchButtons
        property:       "compact"
        value:          gimbalPitchButtons._wantCompact
        when:           !gimbalPitchButtons.pressed
        restoreMode:    Binding.RestoreNone
    }

    Binding {
        target:         gimbalPitchButtons
        property:       "y"
        value:          gimbalPitchButtons._wantY
        when:           !gimbalPitchButtons.pressed
        restoreMode:    Binding.RestoreNone
    }

    FlyViewCruiseSpeedBar {
        id: cruiseSpeedBar

        readonly property real _edgeX: videoFirst ? 0 : toolStrip.visible ? toolStrip.x + toolStrip.width + _toolsMargin : _toolsMargin
        /// Between the PiP view and the stick at the edge, unless that is too low on a small screen
        readonly property bool atEdge: _bottomAt(_edgeX) - _topAt(_edgeX) - _toolsMargin >= minimumHeight
        readonly property real _top: atEdge ? _topAt(_edgeX) : 0
        readonly property real _freeHeight: _bottomAt(x) - _top - _toolsMargin
        readonly property real _wantHeight: Math.min(fullHeight, _freeHeight)
        readonly property real _wantY: _top + Math.max(0, (_freeHeight - _wantHeight) / 2)
        readonly property bool _pipOnTop: pipViewRect.width > 0 && pipViewRect.y < _root.height * 0.3

        function _topAt(left) {
            return _pipOnTop && pipViewRect.x < left + width ? pipViewRect.y + pipViewRect.height + _toolsMargin : _toolsMargin
        }

        function _bottomAt(left) {
            const cluster = flightCluster.visible ? Qt.rect(flightCluster.x, flightCluster.y, flightCluster.width, flightCluster.height)
                                                  : Qt.rect(0, 0, 0, 0)
            let bottom = _root.height
            for (const rect of [_pipOnTop ? Qt.rect(0, 0, 0, 0) : pipViewRect, _occluders.virtualJoystickLeft, cluster]) {
                if (rect.width > 0 && rect.x < left + width && rect.x + rect.width > left) {
                    bottom = Math.min(bottom, rect.y)
                }
            }
            return bottom
        }

        x: {
            if (atEdge) {
                return _edgeX
            }
            return gimbalPitchButtons.visible ? gimbalPitchButtons.x + gimbalPitchButtons.width + _toolsMargin
                                              : gimbalPitchButtons.x
        }
        z: QGroundControl.zOrderWidgets
        vehicle: _activeVehicle
        missionController: _missionController
        buttonSize: _touchSize
        placed: !!mapControl && !toolStrip.dropPanelVisible && !clean
    }

    // Stays put under the finger, as the gimbal buttons do
    Binding {
        target:         cruiseSpeedBar
        property:       "y"
        value:          cruiseSpeedBar._wantY
        when:           !cruiseSpeedBar.dragging
        restoreMode:    Binding.RestoreNone
    }

    Binding {
        target:         cruiseSpeedBar
        property:       "height"
        value:          cruiseSpeedBar._wantHeight
        when:           !cruiseSpeedBar.dragging
        restoreMode:    Binding.RestoreNone
    }

    FlyViewAirspaceLookup {
        id: airspaceLookup

        /// Banners start below
        readonly property real bannerTop: visible ? height + _toolsMargin : 0
        readonly property real _left: {
            let left = 0
            if (pipViewRect.width > 0 && pipViewRect.y < height) {
                left = pipViewRect.x + pipViewRect.width + _toolsMargin
            }
            if (gimbalPitchButtons.visible && gimbalPitchButtons.y < height) {
                left = Math.max(left, gimbalPitchButtons.x + gimbalPitchButtons.width + _toolsMargin)
            }
            if (videoFirst) {
                return left
            }
            return Math.max(left, mapScaleRow.x + (mapScaleRow.coversMap ? mapScaleRow.width + _toolsMargin : 0))
        }
        readonly property real _right: (videoFirst && mapScaleRow.coversMap ? mapScaleRow.x : _occluders.topRight.x)
                                       - _toolsMargin

        x: Math.max(_left, Math.min((_root.width - width) / 2, _right - width))
        z: QGroundControl.zOrderWidgets
        mapControl: _root.mapControl
        vehicle: _activeVehicle
        shown: !clean && QGCViewer3DManager.displayMode !== QGCViewer3DManager.View3D
    }

    Binding {
        target: mapControl
        property: "lookupPicking"
        value: airspaceLookup.picking
    }

    FlyViewAirspaceBanner {
        readonly property real _left: pipViewRect.width > 0 && pipViewRect.y < _root.height * 0.3 ? pipViewRect.x + pipViewRect.width + _toolsMargin : 0
        readonly property real _right: Math.max(_left, Math.min(_root.width * 0.8, _occluders.topRight.x - _toolsMargin))

        maximumWidth: Math.min(ScreenTools.defaultFontPixelWidth * 64, _right - _left)
        x: Math.max(_left, Math.min((_root.width - width) / 2, _right - width))
        y: obstacleEventBanner.visible ? obstacleEventBanner.y + obstacleEventBanner.height + _toolsMargin
                                       : obstacleNearBanner.bottomEdge
        z: QGroundControl.zOrderTopMost
        vehicle: _activeVehicle
    }

    ObstacleEventBanner {
        id: obstacleEventBanner
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(parent.height * 0.15, obstacleNearBanner.bottomEdge)
        z: QGroundControl.zOrderTopMost
        vehicle: _activeVehicle
    }

    VehicleWarnings {
        anchors.centerIn:   parent
        z:                  QGroundControl.zOrderTopMost
    }

    Row {
        id:                 mapScaleRow
        // Left of what else is in the corner, as the terrain progress for a while after connecting
        x:                  videoFirst ? _cornerLeft - (_cornerLeft < _root.width ? _toolsMargin : 0) - width
                                       : toolStrip.x + toolStrip.width + _toolsMargin
        y:                  videoFirst ? topRightColumnLayout.y : 0
        layoutDirection:    videoFirst ? Qt.RightToLeft : Qt.LeftToRight
        spacing:            _toolsMargin

        readonly property real _cornerLeft: {
            if (topRightPanel.visible) {
                return topRightPanel.x
            }
            if (gripperPanel.visible) {
                return gripperPanel.x
            }
            return topRightColumnLayout.width > 0 || !cameraColumn.visible ? topRightColumnLayout.x : cameraColumn.x
        }

        // MapScale auto-hides by fading opacity, not visibility
        property bool coversMap: geoMapControls.visible || (mapScale.visible && mapScale.opacity > 0)

        // Google Earth-style camera controls, GeoMap engine only
        GeoMapControls {
            id:      geoMapControls
            minimumButtonSize: videoFirst ? _touchSize : 0
            geoMap:  mapControl && mapControl.geoMap ? mapControl.geoMap : null
            visible: !!geoMap && !ScreenTools.isTinyScreen && QGCViewer3DManager.displayMode !== QGCViewer3DManager.View3D && mapControl.pipState.state === mapControl.pipState.fullState
        }

        MapScale {
            id:                     mapScale
            anchors.verticalCenter: parent.verticalCenter
            mapControl:             _mapControl
            autoHide:               true
            // geoMap check: scale is ill-defined under the GeoMap engine's 3D
            // tilt; isTopDown keeps it hidden until the 3D->2D tilt animation lands
            visible:                !ScreenTools.isTinyScreen && QGroundControl.corePlugin.options.flyView.showMapScale && QGCViewer3DManager.displayMode !== QGCViewer3DManager.View3D && mapControl && mapControl.pipState.state === mapControl.pipState.fullState &&
                                    (!mapControl.geoMap || (mapControl.geoMap.camera.mode === GeoMapCamera.Mode2D && mapControl.geoMap.camera.isTopDown))
        }
    }

    Viewer3DScaleBar {
        objectName:         "viewer3DScaleBar"
        anchors.left:       toolStrip.right
        anchors.leftMargin: _toolsMargin
        anchors.top:        parent.top
        controller:         _root.viewer3DCameraController
        autoHide:           true
        visible:            !ScreenTools.isTinyScreen && QGroundControl.corePlugin.options.flyView.showMapScale && QGCViewer3DManager.displayMode === QGCViewer3DManager.View3D && !!_root.viewer3DCameraController
    }
}
