import QtQuick

import QGroundControl
import QGroundControl.Controls

/// Tells the direction and distance of the nearest obstacle while it is close.
Rectangle {
    id: root
    objectName: "obstacleNearBanner"

    required property var vehicle
    property bool shown: true

    readonly property bool _danger: proximity.nearestLevel === ProximityRadarValues.Danger
    readonly property bool _near: _danger || proximity.nearestLevel === ProximityRadarValues.Caution

    // Clockwise from the nose, as the sectors
    readonly property var _directions: [
        qsTr("Obstacle ahead %1"),
        qsTr("Obstacle ahead right %1"),
        qsTr("Obstacle right %1"),
        qsTr("Obstacle behind right %1"),
        qsTr("Obstacle behind %1"),
        qsTr("Obstacle behind left %1"),
        qsTr("Obstacle left %1"),
        qsTr("Obstacle ahead left %1")
    ]

    width: label.width + ScreenTools.defaultFontPixelHeight * 2
    height: label.height + ScreenTools.defaultFontPixelHeight * 0.75
    radius: height / 2
    color: _danger ? qgcPal.errorIndicator : qgcPal.alertBackground
    visible: shown && proximity.available && !proximity.stale && _near
             && QGroundControl.settingsManager.flyViewSettings.showObstacleRadar.rawValue

    QGCPalette {
        id: qgcPal
        colorGroupEnabled: true
    }

    ProximityRadarValues {
        id: proximity
        vehicle: root.vehicle
    }

    QGCLabel {
        id: label
        anchors.centerIn: parent
        text: root._near ? root._directions[proximity.nearestSector].arg(proximity.nearestText) : ""
        color: root._danger ? qgcPal.indicatorText : qgcPal.alertText
        font.pointSize: ScreenTools.mediumFontPointSize
        font.bold: true
    }
}
