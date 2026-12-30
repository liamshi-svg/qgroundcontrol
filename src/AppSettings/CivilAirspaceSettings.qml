pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

SettingsPage {
    id: root
    objectName: "settingsPage_CivilAirspace"

    readonly property var _options: AccessController.airspaceOptions
    readonly property var _monitor: mainWindow.civilAirspaceMonitor

    QGCGroupBox {
        Layout.fillWidth: true
        heading: qsTr("Civil Airspace")
        headingDescription: qsTr("Uses the offline airspace snapshot for map display and alerts.")

        QGCCheckBoxSlider {
            objectName: "civilAirspace_enabled"
            Layout.fillWidth: true
            text: qsTr("Enable civil airspace")
            checked: root._options.enabled
            onClicked: {
                AccessController.setAirspaceOption("enabled", checked)
                checked = Qt.binding(() => root._options.enabled)
            }
        }

        QGCCheckBoxSlider {
            Layout.fillWidth: true
            text: qsTr("Show boundaries on the map")
            checked: root._options.map
            onClicked: {
                AccessController.setAirspaceOption("map", checked)
                checked = Qt.binding(() => root._options.map)
            }
        }

        QGCCheckBoxSlider {
            Layout.fillWidth: true
            text: qsTr("Show red-zone pop-up alerts")
            checked: root._options.alerts
            onClicked: {
                AccessController.setAirspaceOption("alerts", checked)
                checked = Qt.binding(() => root._options.alerts)
            }
        }

        QGCCheckBoxSlider {
            objectName: "civilAirspace_voice"
            Layout.fillWidth: true
            text: qsTr("Speak when entering or leaving a red or yellow zone")
            checked: root._options.voice
            onClicked: {
                AccessController.setAirspaceOption("voice", checked)
                checked = Qt.binding(() => root._options.voice)
            }
        }

        QGCCheckBoxSlider {
            objectName: "civilAirspace_stop"
            Layout.fillWidth: true
            text: qsTr("Stop the vehicle before a red zone (Hold)")
            checked: root._options.stop
            onClicked: {
                AccessController.setAirspaceOption("stop", checked)
                checked = Qt.binding(() => root._options.stop)
            }
        }

        QGCLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pointSize: ScreenTools.smallFontPointSize
            text: qsTr("Switches to Hold when the vehicle flies towards a red zone. Not for fixed wings, nor while returning or landing. It needs the link to this station, and moving the sticks can take over again. Turn it off for flights with a permit.")
        }
    }

    QGCGroupBox {
        Layout.fillWidth: true
        heading: qsTr("Airspace Data")
        headingDescription: qsTr("The data comes from the public GIS of the Civil Aeronautics Administration, and its terms of use have not been evaluated. It is not part of this app: add or update it with the TTGCS airspace updater, then press Reload.")

        QGCLabel {
            objectName: "civilAirspace_dataStatus"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: root._monitor.dataAvailable ? qsTr("Data date: %1").arg(root._monitor.datasetDate || qsTr("Unknown"))
                                              : qsTr("No airspace data is loaded.")
        }

        QGCLabel {
            Layout.fillWidth: true
            visible: root._monitor.dataAvailable
            wrapMode: Text.WrapAnywhere
            text: qsTr("Loaded from: %1").arg(root._monitor.dataSource)
        }

        QGCLabel {
            objectName: "civilAirspace_dataFolder"
            Layout.fillWidth: true
            wrapMode: Text.WrapAnywhere
            text: qsTr("Folder for airspace data: %1").arg(ScreenTools.isMobile ? root._monitor.extraDirectory : root._monitor.dataFolder)
        }

        QGCButton {
            objectName: "civilAirspace_reload"
            text: qsTr("Reload")
            onClicked: root._monitor.reload()
        }
    }
    QGCGroupBox {
        Layout.fillWidth: true
        heading: qsTr("Map Appearance")
        headingDescription: qsTr("Red zones use a translucent fill. Yellow zones show only their outlines.")
        enabled: root._options.map

        QGCLabel {
            Layout.fillWidth: true
            text: qsTr("Red fill opacity: %1%").arg(Math.round(opacitySlider.value))
        }

        Slider {
            id: opacitySlider
            objectName: "civilAirspace_redOpacity"
            Layout.fillWidth: true
            from: 10
            to: 90
            stepSize: 1
            value: root._options.redPercent

            function save() {
                AccessController.setAirspaceOption("redPercent", Math.round(value))
                value = Qt.binding(() => root._options.redPercent)
            }

            onMoved: {
                if (!pressed) {
                    save()
                }
            }
            onPressedChanged: {
                if (!pressed) {
                    save()
                }
            }
        }
    }
}
