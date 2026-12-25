import QtQuick

import QGroundControl
import QGroundControl.Controls

/// Where a gimbal's camera looks, on a map: a translucent fan as wide as its field of view, pointing up. It begins
/// clear of the vehicle, which is in its center.
Canvas {
    id: root

    readonly property real _halfAngle: {
        const degrees = QGroundControl.settingsManager.gimbalControllerSettings.cameraHFov.rawValue / 2
        return Math.max(10, Math.min(degrees, 70)) * Math.PI / 180
    }

    on_HalfAngleChanged: requestPaint()

    onPaint: {
        const context = getContext("2d")
        context.reset()
        context.translate(width / 2, height / 2)

        const outer = (width / 2) - 2
        const inner = outer * 0.25
        const up = -Math.PI / 2
        context.beginPath()
        context.arc(0, 0, outer, up - _halfAngle, up + _halfAngle, false)
        context.arc(0, 0, inner, up + _halfAngle, up - _halfAngle, true)
        context.closePath()

        const fill = context.createRadialGradient(0, 0, inner, 0, 0, outer)
        fill.addColorStop(0, Qt.alpha(qgcPal.brandPrimary, 0.65))
        fill.addColorStop(1, Qt.alpha(qgcPal.brandPrimary, 0.2))
        context.fillStyle = fill
        context.fill()

        context.lineWidth = 1.5
        context.strokeStyle = Qt.alpha(mapPal.text, 0.7)
        context.stroke()
    }

    QGCPalette { id: qgcPal }

    // Light lines, which show on satellite pictures
    QGCMapPalette {
        id: mapPal
        lightColors: true
    }
}
