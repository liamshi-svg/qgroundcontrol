pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls
import QGroundControl.VideoManager

// Frame rate and bitrate of the measured video source (its resolution where the receiver can't count the bitrate, as
// for the USB camera), orange while a source degrades. While no source is measured, what keeps the video from playing.
// Shown while video is wanted, playing or not: the drawer, which shows each source's statistics and expands to the
// video settings that change a running stream, has the only "Restart Video". The icon shows whether
// the camera is on a gimbal, whose angles follow.
Item {
    id: root

    property bool showIndicator: _stats.valid || _videoWanted
    /// The manager whose sources the indicator reports.
    property VideoManager videoManager: QGroundControl.videoManager

    /// The gimbal's angles are part of the indicator
    readonly property bool showsGimbal: root.showIndicator && gimbalLoader.active

    readonly property VideoStreamController _measuredSource: root.videoManager.measuredSource
    readonly property videoStreamStats _stats: _measuredSource.stats
    readonly property VideoStreamController _primaryStream: root.videoManager.primaryStream
    readonly property int _noVideoReason: root.videoManager.noVideoReason
    // A source is enabled and configured. "Disable when disarmed" takes hasVideo away while it holds, and the stream
    // it keeps from playing is wanted all the same: "Restart Video" plays it.
    readonly property bool _videoWanted: root.videoManager.hasVideo
                                         || (root._noVideoReason === VideoManager.NoVideoReason.DisabledWhileDisarmed
                                             && root._primaryStream.uri !== "")
    // As the video view tells them apart, in fewer words.
    readonly property string _stateText: {
        switch (root._noVideoReason) {
        case VideoManager.NoVideoReason.DisabledWhileDisarmed:
            return qsTr("Disabled while disarmed")
        case VideoManager.NoVideoReason.Stopped:
            return qsTr("Stopped")
        default:
            return root.videoManager.mainSource.reconnecting ? qsTr("Reconnecting") : qsTr("Waiting")
        }
    }

    readonly property Vehicle _activeVehicle: QGroundControl.multiVehicleManager.activeVehicle

    objectName:     "toolbar_videoStreamIndicator"
    width:          indicatorRow.width
    anchors.top:    parent.top
    anchors.bottom: parent.bottom

    QGCPalette { id: qgcPal }

    // Keeps the toolbar from shifting with the figures
    TextMetrics {
        id:     widestFigure
        font:   bitrateLabel.font
        text:   qsTr("%1 M").arg("00.0")
    }

    Row {
        id:             indicatorRow
        anchors.top:    parent.top
        anchors.bottom: parent.bottom
        spacing:        ScreenTools.defaultFontPixelWidth / 2

        QGCColoredImage {
            anchors.verticalCenter: parent.verticalCenter
            width:              height
            height:             parent.height * 0.85
            objectName:         "videoStreamIcon"
            source:             gimbalLoader.active ? "/res/CameraGimbal.png" : "/qmlimages/Camera.svg"
            fillMode:           Image.PreserveAspectFit
            sourceSize.height:  height
            color:              root.videoManager.degraded ? qgcPal.colorOrange : qgcPal.textPrimary
        }

        Column {
            anchors.verticalCenter: parent.verticalCenter
            spacing:                0

            QGCLabel {
                width:      Math.max(implicitWidth, widestFigure.advanceWidth)
                text:       qsTr("%1 fps").arg(root._stats.fps.toFixed(0))
                visible:    root._stats.valid
            }

            QGCLabel {
                id:         bitrateLabel
                width:      Math.max(implicitWidth, widestFigure.advanceWidth)
                // Mbit/s
                text:       root._stats.bitrateKbps >= 0 ? qsTr("%1 M").arg((root._stats.bitrateKbps / 1000).toFixed(1))
                                                         : qsTr("%1p").arg(root._measuredSource.videoSize.height)
                visible:    root._stats.valid
            }

            // In their place, on two lines at most.
            QGCLabel {
                objectName: "videoStreamState"
                width:      Math.min(implicitWidth, ScreenTools.defaultFontPixelWidth * 14)
                text:       root._stateText
                visible:    !root._stats.valid
                wrapMode:   Text.WordWrap
            }
        }

        Loader {
            id:                 gimbalLoader
            anchors.top:        parent.top
            anchors.bottom:     parent.bottom
            active:             root._activeVehicle ? root._activeVehicle.gimbalController.gimbals.count > 0 : false
            sourceComponent:    GimbalIndicator { besideVideo: true }
        }
    }

    MouseArea {
        anchors.fill:   parent
        // The gimbal has a drawer of its own
        anchors.rightMargin: gimbalLoader.active ? parent.width - gimbalLoader.x : 0
        onClicked:      mainWindow.showIndicatorDrawer(videoStreamPage, root)
    }

    Component {
        id: videoStreamPage

        ToolIndicatorPage {
            showExpand: true

            contentComponent: Component {
                VideoSourceStats {
                    videoManager: root.videoManager
                }
            }

            expandedComponent: Component {
                ColumnLayout {
                    spacing: ScreenTools.defaultFontPixelHeight / 4

                    VideoStreamSettingsGroup { }

                    VideoDecodingSettingsGroup { }

                    VideoDisplaySettingsGroup { }

                    RowLayout {
                        spacing: ScreenTools.defaultFontPixelWidth

                        QGCButton {
                            objectName: "videoStreamRestartButton"
                            text:       qsTr("Restart Video")
                            visible:    root.videoManager.isStreamSource
                            onClicked:  root.videoManager.startVideo()
                        }

                        QGCButton {
                            text:       qsTr("All Video Settings")
                            visible:    AccessController.canAccess("settings.Video")
                            onClicked: {
                                if (mainWindow.allowViewSwitch()) {
                                    mainWindow.closeIndicatorDrawer()
                                    mainWindow.showSettingsTool("Video")
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
