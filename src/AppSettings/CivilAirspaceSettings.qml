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
