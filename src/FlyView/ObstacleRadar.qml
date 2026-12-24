import QtQuick

import QGroundControl
import QGroundControl.Controls
import QGroundControl.FlyView

/// Obstacles around the vehicle seen from above, the nose up. The closer an obstacle, the further its sector is filled.
Rectangle {
    id: root
    objectName: "obstacleRadar"

    property var vehicle

    readonly property real _diameter: ScreenTools.defaultFontPixelHeight * 6.5
    readonly property real _margin: ScreenTools.defaultFontPixelHeight * 0.25
    readonly property bool _danger: values.nearestLevel === ProximityRadarValues.Danger

    width: content.width + (_margin * 4)
    height: content.height + (_margin * 2)
    radius: ScreenTools.defaultFontPixelHeight * 0.5
    color: Qt.rgba(qgcPal.window.r, qgcPal.window.g, qgcPal.window.b, 0.8)
    border.color: qgcPal.colorRed
    border.width: _danger ? ScreenTools.defaultFontPixelHeight * 0.2 : 0
    visible: values.available
    opacity: values.stale || values.nearestLevel >= ProximityRadarValues.Caution ? 1 : 0.6

    function levelColor(level) {
        switch (level) {
        case ProximityRadarValues.Danger:
            return qgcPal.colorRed
        case ProximityRadarValues.Caution:
            return qgcPal.colorYellow
        default:
            return qgcPal.colorGrey
        }
    }

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    ProximityRadarValues {
        id: values
        vehicle: root.vehicle
        onChanged: sectors.requestPaint()
    }

    Column {
        id: content
        anchors.centerIn: parent
        spacing: root._margin

        Canvas {
            id: sectors
            anchors.horizontalCenter: parent.horizontalCenter
            width: root._diameter
            height: root._diameter

            readonly property real _rim: (width / 2) - 1
            readonly property real _hub: width * 0.17

            /// Angles in degrees clockwise from the nose
            function _ringPath(ctx, from, to, inner) {
                const radians = angle => (angle - 90) * Math.PI / 180
                ctx.beginPath()
                ctx.arc(0, 0, _rim, radians(from), radians(to), false)
                ctx.arc(0, 0, inner, radians(to), radians(from), true)
                ctx.closePath()
            }

            function _hatch(ctx, from, to) {
                ctx.save()
                _ringPath(ctx, from, to, _hub)
                ctx.clip()
                ctx.strokeStyle = qgcPal.textPrimary
                ctx.globalAlpha = 0.5
                ctx.lineWidth = 1
                ctx.beginPath()
                for (let x = -2 * _rim; x < 2 * _rim; x += width / 18) {
                    ctx.moveTo(x - _rim, _rim)
                    ctx.lineTo(x + _rim, -_rim)
                }
                ctx.stroke()
                ctx.restore()
            }

            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                ctx.translate(width / 2, height / 2)
                for (let i = 0; i < values.levels.length; i++) {
                    const level = values.levels[i]
                    const from = (i * 45) - 21.5
                    const to = (i * 45) + 21.5
                    if (level === ProximityRadarValues.Unknown) {
                        _hatch(ctx, from, to)
                        continue
                    }
                    if (level === ProximityRadarValues.Free) {
                        const seen = values.seenPart(i)
                        const seenFrom = Math.max(from, seen.from)
                        const seenTo = Math.min(to, seen.to)
                        if (seenFrom > from) {
                            _hatch(ctx, from, seenFrom)
                        }
                        if (seenTo < to) {
                            _hatch(ctx, seenTo, to)
                        }
                        _ringPath(ctx, seenFrom, seenTo, _hub + ((_rim - _hub) * values.fillStart(i)))
                    } else {
                        _ringPath(ctx, from, to, _hub + ((_rim - _hub) * values.fillStart(i)))
                    }
                    ctx.fillStyle = root.levelColor(level)
                    ctx.fill()
                    if (level === ProximityRadarValues.Danger) {
                        ctx.lineWidth = 2
                        ctx.strokeStyle = qgcPal.textPrimary
                        ctx.stroke()
                    }
                }
            }

            QGCColoredImage {
                anchors.centerIn: parent
                width: sectors._hub * 1.4
                height: width
                sourceSize.height: height
                source: "/qmlimages/vehicleArrowOpaque.svg"
                fillMode: Image.PreserveAspectFit
                color: qgcPal.textPrimary
            }
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: root._margin * 2

            QGCColoredImage {
                anchors.verticalCenter: parent.verticalCenter
                width: distanceLabel.height * 0.7
                height: width
                sourceSize.height: height
                source: "/qmlimages/Yield.svg"
                fillMode: Image.PreserveAspectFit
                color: distanceLabel.color
                visible: root._danger || values.stale
            }

            QGCLabel {
                id: distanceLabel
                objectName: "obstacleRadarDistance"
                text: values.stale ? qsTr("No obstacle data") : values.nearestText
                color: root._danger ? qgcPal.colorRed : qgcPal.textPrimary
                font.bold: root._danger
                font.pointSize: values.stale ? ScreenTools.defaultFontPointSize : ScreenTools.largeFontPointSize
            }
        }
    }
}
