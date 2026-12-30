import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

import QGroundControl
import QGroundControl.Controls
import QGroundControl.FlyView

Item {
    required property var guidedValueSlider

    id:     control
    objectName: "flyViewToolBar"
    width:  parent.width
    height: ScreenTools.toolbarHeight

    property var    _activeVehicle:     QGroundControl.multiVehicleManager.activeVehicle
    property bool   _communicationLost: _activeVehicle ? _activeVehicle.vehicleLinkManager.communicationLost : false
    property color  _mainStatusBGColor: qgcPal.brandPrimary
    property real   _leftRightMargin:   ScreenTools.defaultFontPixelWidth * 0.75
    property var    _guidedController:  globals.guidedControllerFlyView
    property real   _pillMargin:        ScreenTools.defaultFontPixelHeight * 0.2
    property color  _pillColor:         Qt.alpha(qgcPal.window, 0.88)

    /// Where the guided action confirmation goes in the video first layout
    property Item   confirmSlot
    /// Leaves only the vehicle's warnings and values over the video
    property bool   clean:              false
    readonly property bool videoFirst:  QGroundControl.settingsManager.flyViewSettings.flyViewStyle.rawValue === FlyViewSettings.VideoFirst && !!confirmSlot

    function dropMainStatusIndicatorTool(showMessages = false) {
        mainStatusIndicator.dropMainStatusIndicator(showMessages);
    }

    QGCPalette { id: qgcPal }

    DeadMouseArea { anchors.fill: parent }

    QGCFlickable {
        id:                 toolBarFlickable
        anchors.top:        parent.top
        anchors.bottom:     parent.bottom
        anchors.left:       parent.left
        anchors.right:      deviceBatteryPanel.left
        contentWidth:       toolBarLayout.width
        flickableDirection: Flickable.HorizontalFlick

        Row {
            id:         toolBarLayout
            height:     parent.height
            spacing:    0

            Item {
                id:     leftPanel
                width:  leftPanelLayout.implicitWidth + (leftPanelLayout.x * 2)
                height: parent.height
                opacity: control.clean && !control._communicationLost ? 0 : 1
                enabled: opacity > 0

                Rectangle {
                    objectName:         "toolbar_statusPill"
                    anchors.fill:       parent
                    anchors.margins:    control._pillMargin
                    radius:             height / 2
                    color:              control._pillColor
                    visible:            control.videoFirst
                }

                // Gradient background behind Q button and main status indicator
                Rectangle {
                    id:         gradientBackground
                    height:     parent.height
                    width:      mainStatusLayout.width
                    opacity:    qgcPal.windowTransparent.a
                    visible:    !control.videoFirst

                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: _mainStatusBGColor }
                        //GradientStop { position: qgcButton.x + qgcButton.width; color: _mainStatusBGColor }
                        GradientStop { position: 1; color: qgcPal.window }
                    }
                }

                // Standard toolbar background to the right of the gradient
                Rectangle {
                    anchors.left:   gradientBackground.right
                    anchors.right:  parent.right
                    height:         parent.height
                    color:          qgcPal.windowTransparent
                    visible:        !control.videoFirst
                }

                RowLayout {
                    id:         leftPanelLayout
                    x:          control.videoFirst ? ScreenTools.defaultFontPixelHeight * 0.5 : 0
                    height:     parent.height
                    spacing:    ScreenTools.defaultFontPixelWidth * 2

                    RowLayout {
                        id:         mainStatusLayout
                        height:     parent.height
                        spacing:    0

                        QGCToolBarButton {
                            id:                 qgcButton
                            objectName:         "toolbar_qgcLogo"
                            Layout.fillHeight:  true
                            icon.source:        "/res/QGCLogoFull.png"
                            logo:               true
                            onClicked:          control.videoFirst ? mainWindow.showIndicatorDrawer(flyViewMenu, null) : mainWindow.showToolSelectDialog()
                        }

                        Rectangle {
                            Layout.alignment:       Qt.AlignVCenter
                            Layout.preferredWidth:  ScreenTools.defaultFontPixelHeight * 0.6
                            Layout.preferredHeight: Layout.preferredWidth
                            radius:                 width / 2
                            color:                  _mainStatusBGColor
                            visible:                control.videoFirst
                        }

                        MainStatusIndicator {
                            id:                 mainStatusIndicator
                            objectName:         "toolbar_mainStatusIndicator"
                            Layout.fillHeight:  true
                        }
                    }

                    QGCButton {
                        id:         disconnectButton
                        text:       qsTr("Disconnect")
                        onClicked:  _activeVehicle.closeVehicle()
                        visible:    _activeVehicle && _communicationLost
                    }

                    FlightModeIndicator {
                        objectName:         "toolbar_flightModeIndicator"
                        Layout.fillHeight:  true
                        visible:            _activeVehicle
                    }
                }
            }
            Item {
                id:     centerPanel
                // center panel takes up all remaining space in toolbar between left and right panels
                width:  Math.max(guidedActionConfirm.visible && !control.videoFirst ? guidedActionConfirm.width : 0, toolBarFlickable.width - (leftPanel.width + rightPanel.width))
                height: parent.height

                Rectangle {
                    anchors.fill:   parent
                    color:          qgcPal.windowTransparent
                    visible:        !control.videoFirst
                }

                GuidedActionConfirm {
                    id:                         guidedActionConfirm
                    parent:                     control.videoFirst ? control.confirmSlot : centerPanel
                    large:                      control.videoFirst
                    height:                     parent.height
                    anchors.horizontalCenter:   parent.horizontalCenter
                    guidedController:           control._guidedController
                    guidedValueSlider:          control.guidedValueSlider
                    messageDisplay:             guidedActionMessageDisplay
                }
            }

            Item {
                id:     rightPanel
                width:  flyViewIndicators.width
                height: parent.height

                Rectangle {
                    anchors.fill:       parent
                    anchors.margins:    control.videoFirst ? control._pillMargin : 0
                    radius:             control.videoFirst ? height / 2 : 0
                    color:              control.videoFirst ? control._pillColor : qgcPal.windowTransparent
                }

                FlyViewToolBarIndicators {
                    id:     flyViewIndicators
                    height: parent.height
                }
            }
        }
    }

    // Outside of the Flickable, so it stays at the right end however many vehicle indicators there are
    Rectangle {
        id:             deviceBatteryPanel
        objectName:     "toolbar_deviceBatteryPanel"
        anchors.top:    parent.top
        anchors.bottom: parent.bottom
        anchors.right:  parent.right
        width:          deviceBatteryIndicator.showIndicator ? deviceBatteryIndicator.width + ScreenTools.defaultFontPixelHeight * 0.4 * 2 : 0
        color:          control.videoFirst ? "transparent" : qgcPal.windowTransparent

        Rectangle {
            anchors.fill:           parent
            anchors.topMargin:      control._pillMargin
            anchors.bottomMargin:   control._pillMargin
            anchors.rightMargin:    control._pillMargin
            radius:                 height / 2
            color:                  control._pillColor
            visible:                control.videoFirst && deviceBatteryIndicator.showIndicator
        }

        DeviceBatteryIndicator {
            id:                 deviceBatteryIndicator
            anchors.centerIn:   parent
            height:             parent.height
            width:              implicitWidth
            visible:            showIndicator
        }
    }

    // The guided action message display is outside of the GuidedActionConfirm control so that it doesn't end up as
    // part of the Flickable
    Rectangle {
        id:                         guidedActionMessageDisplay
        anchors.top:                control.bottom
        anchors.topMargin:          _margins
        x:                          control.mapFromItem(guidedActionConfirm.parent, guidedActionConfirm.x, 0).x + (guidedActionConfirm.width - guidedActionMessageDisplay.width) / 2
        width:                      Math.max(messageLabel.contentWidth, warningLabel.contentWidth) + (_margins * 2)
        height:                     messageLabel.contentHeight + (_margins * 2)
                                        + (warningLabel.visible ? warningLabel.contentHeight : 0)
        color:                      qgcPal.windowTransparent
        radius:                     ScreenTools.defaultBorderRadius
        visible:                    guidedActionConfirm.visible && !control.videoFirst

        QGCLabel {
            id:         messageLabel
            x:          _margins
            y:          _margins
            width:      ScreenTools.defaultFontPixelWidth * 30
            wrapMode:   Text.WordWrap
            text:       guidedActionConfirm.message
        }

        QGCLabel {
            id:             warningLabel
            anchors.top:    messageLabel.bottom
            x:              _margins
            width:          messageLabel.width
            wrapMode:       Text.WordWrap
            text:           guidedActionConfirm.warning
            color:          qgcPal.warningText
            font.bold:      true
            visible:        text !== ""
        }

        PropertyAnimation {
            id:         messageOpacityAnimation
            target:     guidedActionMessageDisplay
            property:   "opacity"
            from:       1
            to:         0
            duration:   500
        }

        Timer {
            id:             messageFadeTimer
            interval:       4000
            onTriggered:    messageOpacityAnimation.start()
        }
    }

    Component {
        id: flyViewMenu

        FlyViewMenu { }
    }

    ParameterDownloadProgress {
        anchors.fill: parent
    }
}
