import QtQuick

import QGroundControl
import QGroundControl.Controls

/// Ground station symbol for maps. A position that is no longer being updated stays on the map, greyed and labelled.
Item {
    id: control

    property real heading: NaN
    property real rotationOffset: 0     ///< added to heading, for maps which are not north up
    property bool stale: false

    width: image.width
    height: image.height

    // Greys a stale marker: a grey silhouette with the faded symbol on top. Not a shader effect, which drew nothing
    // with software rendering.
    QGCColoredImage {
        anchors.fill: image
        visible: control.stale
        source: image.source
        color: "#b0b0b0"
        fillMode: Image.PreserveAspectFit
        sourceSize.height: image.height
    }

    Image {
        id: image
        source: isNaN(control.heading) ? "/res/QGCLogoFull.png" : "/res/QGCLogoArrow.svg"
        mipmap: true
        antialiasing: true
        fillMode: Image.PreserveAspectFit
        height: ScreenTools.defaultFontPixelHeight * (isNaN(control.heading) ? 1.75 : 2.5)
        sourceSize.height: height
        opacity: control.stale ? 0.35 : 1
        transform: Rotation {
            origin.x: image.width / 2
            origin.y: image.height / 2
            angle: isNaN(control.heading) ? 0 : control.heading + control.rotationOffset
        }
    }

    QGCLabel {
        objectName: "gcsPositionStaleLabel"
        anchors.top: image.bottom
        anchors.horizontalCenter: image.horizontalCenter
        visible: control.stale
        text: qsTr("Position outdated")
        font.pointSize: ScreenTools.smallFontPointSize
        color: "white"
        style: Text.Outline
        styleColor: "black"
    }
}
