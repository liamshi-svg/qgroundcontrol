import QtQuick

import QGroundControl
import QGroundControl.Controls
import QGroundControl.FlyView

/// Obstacles around the vehicle seen from above, the nose up. The closer an obstacle, the further its sector is filled.
Item {
    id: root
    objectName: "obstacleRadar"

    property var vehicle

    // Small, medium and large
    readonly property int _size: Math.min(QGroundControl.settingsManager.flyViewSettings.obstacleRadarSize.rawValue, 2)
    readonly property real _diameter: ScreenTools.defaultFontPixelHeight * [4.5, 6.5, 9][_size]
    readonly property real _margin: ScreenTools.defaultFontPixelHeight * 0.25
    readonly property bool _danger: values.nearestLevel === ProximityRadarValues.Danger

    function levelColor(level) {
        switch (level) {
        case ProximityRadarValues.Danger:
            return qgcPal.colorRed
        case ProximityRadarValues.Caution:
            return qgcPal.colorYellow
        default:
            return Qt.alpha(mapPal.text, 0.45)
        }
    }

    width: content.width
    height: content.height + _margin
    visible: values.available && QGroundControl.settingsManager.flyViewSettings.showObstacleRadar.rawValue

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    // Light on dark, as over satellite pictures: the radar is on its own dark disc
    QGCMapPalette {
        id: mapPal
        lightColors: true
    }

    ProximityRadarValues {
        id: values
        vehicle: root.vehicle
        onChanged: sectors.requestPaint()
    }

    Column {
        id: content
        spacing: root._margin

        Canvas {
            id: sectors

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
                ctx.strokeStyle = mapPal.text
                ctx.globalAlpha = 0.3
                ctx.lineWidth = 1
                ctx.beginPath()
                for (let x = -2 * _rim; x < 2 * _rim; x += width / 18) {
                    ctx.moveTo(x - _rim, _rim)
                    ctx.lineTo(x + _rim, -_rim)
                }
                ctx.stroke()
                ctx.restore()
            }

            anchors.horizontalCenter: parent.horizontalCenter
            width: root._diameter
            height: root._diameter

            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                ctx.translate(width / 2, height / 2)
                ctx.fillStyle = Qt.alpha(mapPal.textOutline, 0.45)
                ctx.beginPath()
                ctx.arc(0, 0, _rim, 0, 2 * Math.PI)
                ctx.fill()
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
                        ctx.strokeStyle = mapPal.text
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
                color: mapPal.text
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
                color: root._danger ? qgcPal.colorRed : mapPal.text
                style: Text.Outline
                styleColor: mapPal.textOutline
                font.bold: root._danger
                font.pointSize: values.stale || (root._size === 0) ? ScreenTools.defaultFontPointSize : ScreenTools.largeFontPointSize
            }
        }
    }
}
