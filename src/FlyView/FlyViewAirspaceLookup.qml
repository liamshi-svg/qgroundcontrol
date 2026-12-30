import QtQuick
import QtQuick.Controls
import QtPositioning

import QGroundControl
import QGroundControl.Controls
import QGroundControl.Toolbar

/// Tells whether a position, typed or tapped on the map, is in a red or yellow zone. While it is open a tap on the map
/// looks up the position instead of offering the guided actions.
Item {
    id: root

    required property var mapControl
    required property var vehicle
    property bool shown: true

    readonly property bool picking: visible && _expanded
    readonly property bool _armed: !!vehicle && vehicle.armed
    readonly property var _monitor: mainWindow.civilAirspaceMonitor
    readonly property real _margins: ScreenTools.defaultFontPixelWidth
    readonly property bool _wanted: mainWindow.civilAirspaceEnabled && AccessController.airspaceOptions.lookup
    property bool _expanded: true
    property string _status: ""

    /// @return The position in the input, invalid if there is none
    function _typedCoordinate() {
        const number = /^[-+]?\d+(\.\d+)?$/
        const numbersIn = text => text.replace(/[()（）°]/g, " ").split(/[\s,，、]+/).filter(part => part !== "")
        // A pair as map apps copy it fits into either input
        const pasted = [latitudeField, longitudeField].map(field => numbersIn(field.text))
                                                      .find(parts => parts.length === 2)
        const parts = pasted || numbersIn(latitudeField.text + " " + longitudeField.text)
        return parts.length === 2 && parts.every(part => number.test(part))
                ? QtPositioning.coordinate(Number(parts[0]), Number(parts[1])) : QtPositioning.coordinate()
    }

    function lookupTyped() {
        const coordinate = _typedCoordinate()
        if (!coordinate.isValid) {
            _clearResult()
            _status = qsTr("Enter latitude and longitude in degrees, such as 25.0330 and 121.5654")
            return
        }
        lookup(coordinate, true)
    }

    function lookup(coordinate, zoomIn) {
        latitudeField.text = coordinate.latitude.toFixed(6)
        longitudeField.text = coordinate.longitude.toFixed(6)
        latitudeField.focus = false
        longitudeField.focus = false

        const result = _monitor.lookup(coordinate)
        const red = result.state === AirspaceMonitor.Red
        const yellow = result.state === AirspaceMonitor.Yellow
        let color = qgcPal.colorGrey
        if (red) {
            color = qgcPal.errorIndicator
            _status = qsTr("In a red zone (no-fly)")
        } else if (yellow) {
            color = qgcPal.colorYellow
            _status = qsTr("In a yellow zone (restricted)")
        } else if (result.state === AirspaceMonitor.Clear) {
            color = qgcPal.successIndicator
            _status = qsTr("In no red or yellow zone of the loaded data")
        } else if (result.state === AirspaceMonitor.Loading) {
            _status = qsTr("The airspace data is still loading, try again")
        } else {
            _status = qsTr("No airspace data is loaded: zones cannot be checked")
        }
        if (mapControl) {
            mapControl.showLookup(coordinate, color, zoomIn)
        }

        if (!red && !yellow) {
            dialog.close()
            return
        }
        dialog.title = red ? qsTr("Red airspace zone") : qsTr("Yellow airspace zone")
        dialog.text = [qsTr("Position: %1, %2").arg(latitudeField.text).arg(longitudeField.text),
                       ...Array.from(result.details),
                       qsTr("Data date: %1").arg(_monitor.datasetDate)].join("\n\n")
        dialog.open()
    }

    function _clearResult() {
        _status = ""
        dialog.close()
        if (mapControl) {
            mapControl.clearLookup()
        }
    }

    width: _expanded ? panel.width : openButton.width
    height: _expanded ? panel.height : openButton.height
    visible: shown && _wanted

    on_WantedChanged: _expanded = true
    onPickingChanged: {
        if (!picking) {
            _clearResult()
        }
    }
    // In flight a tap on the map has to offer the guided actions again, unless the pilot opens the input
    on_ArmedChanged: {
        if (_armed) {
            _expanded = false
        }
    }

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    QGCButton {
        id: openButton
        objectName: "airspaceLookupOpen"
        text: qsTr("Check airspace")
        visible: !root._expanded
        onClicked: root._expanded = true
    }

    Rectangle {
        id: panel
        objectName: "airspaceLookupPanel"
        width: inputs.width + (root._margins * 2)
        height: content.height + (root._margins * 1.5)
        radius: ScreenTools.defaultBorderRadius
        color: qgcPal.window
        border.color: qgcPal.borderSubtle
        border.width: 1
        visible: root._expanded

        DeadMouseArea {
            anchors.fill: parent
        }

        Column {
            id: content
            anchors.centerIn: parent
            spacing: root._margins / 2

            Row {
                id: inputs
                spacing: root._margins

                QGCTextField {
                    id: latitudeField
                    objectName: "airspaceLookupLatitude"
                    width: ScreenTools.defaultFontPixelWidth * 13
                    placeholderText: qsTr("Latitude")
                    numericValuesOnly: true
                    onAccepted: {
                        if (root._typedCoordinate().isValid) {
                            root.lookupTyped()
                        } else {
                            longitudeField.forceActiveFocus()
                        }
                    }
                }

                QGCTextField {
                    id: longitudeField
                    objectName: "airspaceLookupLongitude"
                    width: latitudeField.width
                    placeholderText: qsTr("Longitude")
                    numericValuesOnly: true
                    onAccepted: root.lookupTyped()
                }

                QGCButton {
                    objectName: "airspaceLookupGo"
                    height: latitudeField.height
                    text: qsTr("Check")
                    primary: true
                    onClicked: root.lookupTyped()
                }

                QGCColoredImage {
                    objectName: "airspaceLookupClose"
                    anchors.verticalCenter: parent.verticalCenter
                    width: ScreenTools.defaultFontPixelHeight
                    height: width
                    source: "/res/XDelete.svg"
                    fillMode: Image.PreserveAspectFit
                    color: qgcPal.textPrimary

                    QGCMouseArea {
                        anchors.fill: parent
                        anchors.margins: -root._margins
                        onClicked: root._expanded = false
                    }
                }
            }

            QGCLabel {
                objectName: "airspaceLookupStatus"
                width: inputs.width
                wrapMode: Text.Wrap
                font.pointSize: ScreenTools.smallFontPointSize
                text: root._status || qsTr("Type a position or tap the map")
            }
        }
    }

    // Not modal, so that the sticks still work and a tap on the map looks up the next position
    AirspaceDialog {
        id: dialog
        objectName: "airspaceLookupDialog"
        modal: false
        closePolicy: Popup.CloseOnEscape
        actionText: qsTr("OK")
        actionRole: DialogButtonBox.AcceptRole
    }

    Connections {
        target: root.mapControl
        function onLookupPicked(coordinate) { root.lookup(coordinate, false) }
    }
}
