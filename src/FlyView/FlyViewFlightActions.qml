import QtQuick

import QGroundControl
import QGroundControl.Controls

/// The two guided actions that matter most right now, large enough for a thumb.
Row {
    id: root

    required property var guidedController
    required property real buttonSize
    property bool shown: true

    readonly property var _vehicle: QGroundControl.multiVehicleManager.activeVehicle
    readonly property bool _underway: guidedController.takeoffLandSlotShowsLand
    readonly property bool _startsMission: !guidedController.showPause && guidedController.showStartMission
    readonly property bool _continuesMission: !guidedController.showPause && guidedController.showContinueMission

    function _confirm(action) {
        guidedController.closeAll()
        guidedController.confirmAction(action)
    }

    spacing: ScreenTools.defaultFontPixelWidth
    visible: shown && !!_vehicle

    QGCButton {
        objectName: "flyViewSecondaryAction"
        height: root.buttonSize
        width: Math.max(implicitWidth, height)
        backRadius: height / 2
        pointSize: ScreenTools.mediumFontPointSize
        fontWeight: Font.Bold
        visible: root.guidedController.showPause || root._startsMission || root._continuesMission
        enabled: !root._startsMission || root.guidedController.startMissionReady
        text: {
            if (root._startsMission) {
                return root.guidedController.startMissionTitle
            }
            return root._continuesMission ? root.guidedController.continueMissionTitle
                                          : root.guidedController.pauseTitle
        }
        onClicked: {
            if (root._startsMission) {
                root._confirm(root.guidedController.actionStartMission)
            } else if (root._continuesMission) {
                root._confirm(root.guidedController.actionContinueMission)
            } else {
                root._confirm(root.guidedController.actionPause)
            }
        }
    }

    QGCButton {
        objectName: "flyViewPrimaryAction"
        height: root.buttonSize
        width: Math.max(implicitWidth, height)
        backRadius: height / 2
        pointSize: ScreenTools.mediumFontPointSize
        fontWeight: Font.Bold
        primary: true
        visible: !root._underway || (!!root._vehicle && root._vehicle.rtlFlightMode !== "")
        enabled: root._underway ? root.guidedController.showRTL
                                : root.guidedController.showTakeoff && root.guidedController.takeoffReady
        text: root._underway ? root.guidedController.rtlTitle : root.guidedController.takeoffTitle
        onClicked: root._confirm(root._underway ? root.guidedController.actionRTL
                                                : root.guidedController.actionTakeoff)
    }
}
