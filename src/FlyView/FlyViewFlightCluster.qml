import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

/// The flight values in one bar around a compass, whose rim shows the obstacles around the vehicle.
Rectangle {
    id: root

    required property var vehicle
    /// Below 1 the bar shrinks to fit a narrow screen
    property real fit: 1

    readonly property real fullWidth: (widestValue.advanceWidth * 4) + (ScreenTools.defaultFontPixelWidth * 4) + (_fullHeight * 1.7)
    readonly property real _fullHeight: ScreenTools.defaultFontPixelHeight * 4.5
    readonly property real _valueWidth: widestValue.advanceWidth * fit

    readonly property bool _showObstacles: QGroundControl.settingsManager.flyViewSettings.showObstacleRadar.rawValue
                                           && proximity.available

    component FlightValue: ColumnLayout {
        id: flightValue

        property string label
        property var fact
        property real fit: 1

        spacing: 0

        QGCLabel {
            Layout.alignment: Qt.AlignHCenter
            text: flightValue.fact && flightValue.fact.units !== "" ? flightValue.label + " " + flightValue.fact.units
                                                                    : flightValue.label
            font.pointSize: ScreenTools.smallFontPointSize * Math.max(0.85, flightValue.fit)
        }

        QGCLabel {
            Layout.alignment: Qt.AlignHCenter
            text: flightValue.fact ? flightValue.fact.valueString : "–"
            font.pointSize: ScreenTools.largeFontPointSize * flightValue.fit
            font.bold: true
        }
    }

    objectName: "flyViewFlightCluster"
    width: fullWidth * fit
    height: _fullHeight * fit
    radius: height / 2
    color: Qt.alpha(qgcPal.window, 0.88)

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    // Fixed columns keep the bar from moving with the figures
    TextMetrics {
        id: widestValue
        font.family: ScreenTools.normalFontFamily
        font.pointSize: ScreenTools.largeFontPointSize
        font.bold: true
        text: "-000.0"
    }

    DeadMouseArea {
        anchors.fill: parent
    }

    ProximityRadarValues {
        id: proximity
        vehicle: root.vehicle
        onChanged: rim.requestPaint()
    }

    RowLayout {
        id: row
        anchors.centerIn: parent
        height: parent.height
        spacing: ScreenTools.defaultFontPixelWidth * root.fit

        FlightValue {
            label: qsTr("Distance")
            fit: root.fit
            Layout.preferredWidth: root._valueWidth
            fact: root.vehicle ? root.vehicle.distanceToHome : null
        }

        FlightValue {
            label: qsTr("Speed")
            fit: root.fit
            Layout.preferredWidth: root._valueWidth
            fact: root.vehicle ? root.vehicle.groundSpeed : null
        }

        Item {
            id: compass

            readonly property real _heading: root.vehicle ? root.vehicle.heading.rawValue : NaN
            readonly property bool _showNearest: root._showObstacles && proximity.nearestSector >= 0
            /// Too small for the arrow, the N and two lines of text
            readonly property bool _small: root.fit < 0.8
            readonly property real _headingY: _showNearest ? (_small ? 0.2 : 0.32) : 0.56

            Layout.preferredWidth: root.height
            Layout.preferredHeight: root.height

            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: qgcPal.windowCard
            }

            Canvas {
                id: rim

                function _color(level) {
                    switch (level) {
                    case ProximityRadarValues.Danger:
                        return qgcPal.colorRed
                    case ProximityRadarValues.Caution:
                        return qgcPal.colorYellow
                    default:
                        return qgcPal.colorGreen
                    }
                }

                anchors.fill: parent
                visible: root._showObstacles
                opacity: proximity.stale ? 0.35 : 1

                onVisibleChanged: requestPaint()

                onPaint: {
                    const ctx = getContext("2d")
                    ctx.reset()
                    ctx.translate(width / 2, height / 2)
                    for (let i = 0; i < proximity.levels.length; i++) {
                        const level = proximity.levels[i]
                        // Nothing known of a direction is not the same as free, so it stays empty
                        if (level === ProximityRadarValues.Unknown) {
                            continue
                        }
                        const seen = level === ProximityRadarValues.Free ? proximity.seenPart(i)
                                                                         : { from: i * 45 - 22.5, to: i * 45 + 22.5 }
                        const near = level !== ProximityRadarValues.Free
                        ctx.lineWidth = width * (near ? 0.09 : 0.04)
                        ctx.strokeStyle = _color(level)
                        ctx.beginPath()
                        ctx.arc(0, 0, (width - ctx.lineWidth) / 2, (seen.from - 88.5) * Math.PI / 180,
                                (seen.to - 91.5) * Math.PI / 180, false)
                        ctx.stroke()
                    }
                }
            }

            QGCLabel {
                readonly property real _angle: -compass._heading * Math.PI / 180
                // Clear of the lines of text whatever the heading
                readonly property real _distance: compass.width * (compass._showNearest ? 0.36 : 0.33)

                x: (parent.width - width) / 2 + _distance * Math.sin(_angle)
                y: (parent.height - height) / 2 - _distance * Math.cos(_angle)
                text: qsTr("N")
                color: qgcPal.errorText
                font.pointSize: ScreenTools.smallFontPointSize
                font.bold: true
                visible: !isNaN(compass._heading) && !(compass._showNearest && compass._small)
            }

            QGCColoredImage {
                anchors.horizontalCenter: parent.horizontalCenter
                y: parent.height * (compass._showNearest ? 0.2 : 0.24)
                width: parent.width * (compass._showNearest ? 0.14 : 0.3)
                height: width
                visible: !(compass._showNearest && compass._small)
                sourceSize.height: height
                source: proximity.stale && root._showObstacles ? "/qmlimages/Yield.svg"
                                                               : "/qmlimages/vehicleArrowOpaque.svg"
                fillMode: Image.PreserveAspectFit
                color: qgcPal.accent
            }

            QGCLabel {
                id: headingLabel
                objectName: "flightClusterHeading"
                anchors.horizontalCenter: parent.horizontalCenter
                y: parent.height * compass._headingY
                text: isNaN(compass._heading) ? "–" : compass._heading.toFixed(0) + "°"
                font.pointSize: ScreenTools.defaultFontPointSize * Math.max(0.85, root.fit)
                font.bold: true
            }

            QGCLabel {
                objectName: "flightClusterNearestObstacle"
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: headingLabel.bottom
                text: proximity.nearestText
                color: proximity.nearestLevel === ProximityRadarValues.Danger ? qgcPal.errorText : qgcPal.textPrimary
                font.pointSize: ScreenTools.defaultFontPointSize * Math.max(0.85, root.fit)
                font.bold: true
                visible: compass._showNearest
            }
        }

        FlightValue {
            label: qsTr("Altitude")
            fit: root.fit
            Layout.preferredWidth: root._valueWidth
            fact: root.vehicle ? root.vehicle.altitudeRelative : null
        }

        FlightValue {
            label: qsTr("Climb")
            fit: root.fit
            Layout.preferredWidth: root._valueWidth
            fact: root.vehicle ? root.vehicle.climbRate : null
        }
    }
}
