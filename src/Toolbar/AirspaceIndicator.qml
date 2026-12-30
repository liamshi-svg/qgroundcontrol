pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

import QGroundControl
import QGroundControl.Controls
import QGroundControl.Toolbar

Item {
    id: root

    readonly property var monitor: mainWindow.civilAirspaceMonitor
    readonly property bool showIndicator: true
    readonly property bool _working: mainWindow.civilAirspaceEnabled && monitor.dataAvailable
    readonly property bool _missing: !mainWindow.civilAirspaceEnabled || monitor.state === AirspaceMonitor.MissingData
    readonly property bool _alertsEnabled: AccessController.airspaceOptions.alerts
    readonly property var _vehicle: QGroundControl.multiVehicleManager.activeVehicle
    readonly property bool _connected: _working && _vehicle !== null && _vehicle !== undefined
                                       && !_vehicle.vehicleLinkManager.communicationLost
    readonly property var _palette: QGroundControl.globalPalette
    readonly property string _status: {
        if (!mainWindow.civilAirspaceEnabled) {
            return qsTr("Airspace alerts off")
        }
        switch (monitor.state) {
        case AirspaceMonitor.Loading: return qsTr("Loading airspace data")
        case AirspaceMonitor.MissingData: return qsTr("Airspace data unavailable")
        case AirspaceMonitor.Disconnected: return qsTr("Airspace: disconnected")
        case AirspaceMonitor.WaitingForPosition: return qsTr("Waiting for position")
        case AirspaceMonitor.Stale: return qsTr("Position data stale")
        case AirspaceMonitor.Clear: return qsTr("No loaded zone matched")
        case AirspaceMonitor.Yellow: return qsTr("Airspace: yellow zone")
        case AirspaceMonitor.Red: return qsTr("Airspace: red zone")
        }
        return ""
    }

    width: indicator.width
    on_VehicleChanged: {
        monitor.resetVehicle(root._connected)
        warning.close()
    }
    on_ConnectedChanged: monitor.resetVehicle(root._connected)
    on_WorkingChanged: {
        if (!_working) {
            warning.close()
            detailsDialog.close()
        }
    }
    on_AlertsEnabledChanged: {
        if (_alertsEnabled) {
            monitor.resetVehicle(_connected)
        } else {
            warning.close()
        }
    }
    Component.onCompleted: monitor.resetVehicle(root._connected)

    Connections {
        target: root.monitor
        function onRedAlert(reasons) {
            if (!root._working || !root._alertsEnabled) {
                return
            }
            if (warning.visible) {
                warning.reasons = Array.from(new Set(warning.reasons.concat(Array.from(reasons))))
            } else {
                detailsDialog.close()
                warning.reasons = Array.from(reasons)
                warning.open()
            }
        }
    }

    Connections {
        target: root._vehicle
        function onGlobalPositionSampleReceived(coordinate, velocityNorth, velocityEast) {
            if (root._connected) {
                monitor.acceptPosition(coordinate, velocityNorth, velocityEast)
            }
        }
    }

    StatusPill {
        id: indicator
        anchors.verticalCenter: parent.verticalCenter
        text: root._status
        color: root._missing ? root._palette.colorOrange
             : monitor.state === AirspaceMonitor.Red ? root._palette.errorIndicator
             : monitor.state === AirspaceMonitor.Yellow ? root._palette.colorYellow
             : monitor.state === AirspaceMonitor.Clear ? root._palette.successIndicator
             : root._palette.colorGrey
        textColor: monitor.state === AirspaceMonitor.Red || monitor.state === AirspaceMonitor.Clear
                   ? root._palette.indicatorText : "#000000"
    }

    MouseArea {
        anchors.fill: parent
        onClicked: detailsDialog.open()
    }

    component AirspaceDialog: Dialog {
        id: dialog

        required property string actionText
        property int actionRole: DialogButtonBox.RejectRole

        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(parent.width * 0.9, ScreenTools.defaultFontPixelWidth * 72)
        height: Math.min(parent.height * 0.75, ScreenTools.defaultFontPixelHeight * 20)
        modal: true
        onAboutToShow: mainWindow.dismissMapClickPanel()

        background: Rectangle {
            color: QGroundControl.globalPalette.window
            border.color: QGroundControl.globalPalette.borderSubtle
            radius: ScreenTools.defaultBorderRadius
        }

        header: QGCLabel {
            padding: dialog.padding
            text: dialog.title
            font.pointSize: ScreenTools.mediumFontPointSize
            wrapMode: Text.Wrap
        }

        footer: DialogButtonBox {
            background: null
            padding: dialog.padding
            alignment: Qt.AlignRight

            QGCButton {
                text: dialog.actionText
                primary: dialog.actionRole === DialogButtonBox.AcceptRole
                DialogButtonBox.buttonRole: dialog.actionRole
            }
        }
    }

    AirspaceDialog {
        id: detailsDialog
        title: qsTr("Civil airspace")
        actionText: qsTr("Close")
        contentItem: ScrollView {
            contentWidth: availableWidth
            QGCLabel {
                width: detailsDialog.availableWidth
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: [root._status,
                    qsTr("Data date: %1").arg(monitor.datasetDate || qsTr("Unknown")),
                    qsTr("This check uses the loaded snapshot and horizontal position only."),
                    ...Array.from(monitor.details)].join("\n\n")
            }
        }
    }

    AirspaceDialog {
        id: warning
        property var reasons: []
        closePolicy: Popup.NoAutoClose
        title: qsTr("Red airspace zone")
        actionText: qsTr("OK")
        actionRole: DialogButtonBox.AcceptRole
        contentItem: ScrollView {
            contentWidth: availableWidth
            QGCLabel {
                width: warning.availableWidth
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: warning.reasons.join("\n\n") + "\n\n" + qsTr("OK acknowledges this notice only.")
            }
        }
    }
}
