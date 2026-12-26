import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls
import QGroundControl.FactControls

Item {
    id:             control
    objectName:     "toolbar_gimbalIndicator"
    anchors.top:    parent.top
    anchors.bottom: parent.bottom
    width:          gimbalIndicatorRow.width

    /// Part of the video indicator, whose icon stands for the gimbal too
    property bool   besideVideo:                false
    property bool   showIndicator:              gimbals ? gimbals.count : false

    property var    activeVehicle:              QGroundControl.multiVehicleManager.activeVehicle
    property var    gimbalController:           activeVehicle ? activeVehicle.gimbalController : null
    property var    gimbals:                    gimbalController ? gimbalController.gimbals : null
    property var    activeGimbal:               gimbalController ? gimbalController.activeGimbal : null
    property var    multiGimbalSetup:           gimbals ? gimbals.count > 1 : false
    property bool   joystickButtonsAvailable:   activeVehicle ? joystickManager.activeJoystickEnabledForActiveVehicle : false
    property bool   showAzimuth:                QGroundControl.settingsManager.gimbalControllerSettings.toolbarIndicatorShowAzimuth.rawValue

    property var    margins:                    ScreenTools.defaultFontPixelWidth
    property var    panelRadius:                ScreenTools.defaultFontPixelWidth * 0.5
    property var    buttonHeight:               height * 1.6
    property var    squareButtonPadding:        ScreenTools.defaultFontPixelWidth
    property var    separatorHeight:            buttonHeight * 0.9
    property var    settingsPanelVisible:       false

    property var _gimbalControllerSettings: QGroundControl.settingsManager.gimbalControllerSettings
    property bool _retracted:       activeGimbal ? activeGimbal.retracted : false
    property real _anglePointSize:  _retracted ? ScreenTools.smallFontPointSize : ScreenTools.defaultFontPointSize

    /// Names a gimbal as "<manager compid>-<device id>", e.g. "154-1", so that gimbals
    /// belonging to different managers can be told apart.
    function gimbalName(gimbal) {
        return gimbal ? (gimbal.managerCompid.valueString + "-" + gimbal.deviceId.valueString) : ""
    }

    /// Whole degrees, a bearing as the compass gives it
    function angleText(degrees, bearing) {
        if (isNaN(degrees)) {
            return "–"
        }
        const whole = Math.round(degrees)
        return (bearing ? ((whole % 360) + 360) % 360 : whole) + "°"
    }

    QGCPalette { id: qgcPal }

    Row {
        id:             gimbalIndicatorRow
        anchors.top:    parent.top
        anchors.bottom: parent.bottom
        spacing:        ScreenTools.defaultFontPixelWidth / 2

        Column {
            anchors.top:    parent.top
            anchors.bottom: parent.bottom
            spacing:        0
            topPadding:     besideVideo ? (height - gimbalIdLabel.height) / 2 : 0
            visible:        !besideVideo || multiGimbalSetup

            QGCColoredImage {
                id:                      gimbalIndicatorIcon
                visible:                 !besideVideo
                anchors.horizontalCenter: parent.horizontalCenter
                width:                   height
                height:                  multiGimbalSetup ? parent.height - gimbalIdLabel.contentHeight : parent.height
                source:                  "/res/CameraGimbal.png"
                fillMode:                Image.PreserveAspectFit
                sourceSize.height:       height
                color:                   qgcPal.textPrimary

            }

            QGCLabel {
                id:                     gimbalIdLabel
                anchors.horizontalCenter: parent.horizontalCenter
                font.pointSize:         ScreenTools.smallFontPointSize
                text:                   control.gimbalName(activeGimbal)
                color:                  qgcPal.textPrimary
                visible:                multiGimbalSetup
            }
        }

        // Telemetry and status indicator
        ColumnLayout {
            anchors.verticalCenter: parent.verticalCenter
            spacing:                0

            QGCLabel {
                font.pointSize: ScreenTools.smallFontPointSize
                text:           qsTr("Retracted")
                color:          qgcPal.textPrimary
                visible:        _retracted
            }

            RowLayout {
                spacing: margins / 2

                QGCColoredImage {
                    Layout.preferredWidth:  pitchLabel.font.pixelSize
                    Layout.preferredHeight: pitchLabel.font.pixelSize
                    sourceSize.height:      pitchLabel.font.pixelSize
                    source:                 "/qmlimages/AxisArrows.svg"
                    fillMode:               Image.PreserveAspectFit
                    color:                  qgcPal.textPrimary
                }

                QGCLabel {
                    id:                     pitchLabel
                    objectName:             "toolbar_gimbalPitch"
                    Layout.preferredWidth:  widestAngle.advanceWidth
                    horizontalAlignment:    Text.AlignRight
                    font.pointSize:         _anglePointSize
                    text:                   activeGimbal ? control.angleText(activeGimbal.absolutePitch.rawValue, false) : ""
                    color:                  qgcPal.textPrimary
                }
            }

            RowLayout {
                spacing: margins / 2

                QGCColoredImage {
                    Layout.preferredWidth:  panLabel.font.pixelSize
                    Layout.preferredHeight: panLabel.font.pixelSize
                    sourceSize.height:      panLabel.font.pixelSize
                    source:                 "/qmlimages/AxisArrows.svg"
                    fillMode:               Image.PreserveAspectFit
                    rotation:               90
                    color:                  qgcPal.textPrimary
                }

                QGCLabel {
                    id:                     panLabel
                    objectName:             "toolbar_gimbalYaw"
                    Layout.preferredWidth:  widestAngle.advanceWidth
                    horizontalAlignment:    Text.AlignRight
                    font.pointSize:         _anglePointSize
                    text:                   activeGimbal ?
                                                control.angleText((showAzimuth ? activeGimbal.absoluteYaw : activeGimbal.bodyYaw).rawValue, showAzimuth) :
                                                ""
                    color:                  qgcPal.textPrimary
                }

                QGCColoredImage {
                    objectName:             "toolbar_gimbalYawLock"
                    Layout.preferredWidth:  panLabel.font.pixelSize
                    Layout.preferredHeight: panLabel.font.pixelSize
                    sourceSize.height:      panLabel.font.pixelSize
                    source:                 "qrc:/InstrumentValueIcons/lock-closed.svg"
                    fillMode:               Image.PreserveAspectFit
                    color:                  qgcPal.textPrimary
                    visible:                activeGimbal ? activeGimbal.yawLock : false
                }
            }
        }
    }

    // Keeps the toolbar from shifting with the angles
    TextMetrics {
        id:     widestAngle
        font:   pitchLabel.font
        text:   "-180°"
    }

    MouseArea {
        anchors.fill:   parent
        onClicked:      mainWindow.showIndicatorDrawer(gimbalPopup, control)
    }

    Component {
        id: gimbalPopup

        ToolIndicatorPage {
            showExpand:         true
            waitForParameters:  false
            contentComponent:   gimbalContentComponent
            expandedComponent:  gimbalExpandedComponent
        }
    }

    Component {
        id: gimbalContentComponent

        ColumnLayout {
            spacing: ScreenTools.defaultFontPixelWidth / 2

            QGCGroupBox {
                heading: qsTr("Active Gimbal")
                visible: multiGimbalSetup

                QGCComboBox {
                    id:                     gimbalSelectorCombo
                    Layout.fillWidth:       true
                    visible:                multiGimbalSetup
                    onCurrentIndexChanged:  gimbalController.activeGimbal = gimbalController.gimbals.get(currentIndex)

                    function _updateComboModel() {
                        let gimbalModel = []
                        let activeIndex = -1
                        for (var i = 0; i < gimbals.count; i++) {
                            var gimbal = gimbals.get(i)
                            gimbalModel.push(gimbal.deviceName ?
                                                 qsTr("%1 (%2)").arg(gimbal.deviceName).arg(control.gimbalName(gimbal)) :
                                                 qsTr("Gimbal %1").arg(control.gimbalName(gimbal)))
                            if (gimbal === activeGimbal) {
                                activeIndex = i
                            }
                        }
                        gimbalSelectorCombo.model = gimbalModel
                        gimbalSelectorCombo.currentIndex = activeIndex
                    }

                    Component.onCompleted:  _updateComboModel()
                    Connections {
                        target: gimbals
                        function onCountChanged(count) { _updateComboModel() }
                    }
                    Instantiator {
                        model: gimbals
                        delegate: Connections {
                            target: object
                            function onDeviceNameChanged() { gimbalSelectorCombo._updateComboModel() }
                        }
                    }
                }
            }

            QGCGroupBox {
                heading:        qsTr("Commands")
                showDividers:   false

                QGCButton {
                    Layout.fillWidth:   true
                    text:               activeGimbal.yawLock ? qsTr("Yaw Follow") : qsTr("Yaw Lock")
                    visible:            activeGimbal.supportsYawLock
                    onClicked: {
                        gimbalController.setGimbalYawLock(!activeGimbal.yawLock)
                        mainWindow.closeIndicatorDrawer()
                    }
                }

                QGCButton {
                    Layout.fillWidth:   true
                    text:               qsTr("Center")
                    onClicked: {
                        gimbalController.centerGimbal()
                        mainWindow.closeIndicatorDrawer()
                    }
                }

                QGCButton {
                    Layout.fillWidth:   true
                    text:               qsTr("Tilt 90")
                    onClicked: {
                        gimbalController.tilt90Gimbal()
                        mainWindow.closeIndicatorDrawer()
                    }
                }

                QGCButton {
                    Layout.fillWidth:   true
                    text:               qsTr("Point Home")
                    onClicked: {
                        activeVehicle.guidedModeROI(activeVehicle.homePosition, 0)
                        mainWindow.closeIndicatorDrawer()
                    }
                }

                QGCButton {
                    Layout.fillWidth:   true
                    text:               qsTr("Retract")
                    visible:            activeGimbal.supportsRetract
                    onClicked: {
                        gimbalController.setGimbalRetract(true)
                        mainWindow.closeIndicatorDrawer()
                    }
                }

                QGCButton {
                    Layout.fillWidth:   true
                    text:               activeGimbal.gimbalHaveControl ? qsTr("Release Control") : qsTr("Acquire Control")
                    visible:            _gimbalControllerSettings.toolbarIndicatorShowAcquireReleaseControl.rawValue
                    onClicked: {
                        activeGimbal.gimbalHaveControl ? gimbalController.releaseGimbalControl() : gimbalController.acquireGimbalControl()
                        mainWindow.closeIndicatorDrawer()
                    }
                }
            }
        }
    }

    Component {
        id: gimbalExpandedComponent

        ColumnLayout {
            spacing: ScreenTools.defaultFontPixelWidth / 2

            QGCGroupBox {
                heading:        qsTr("On-Screen Control")
                showDividers:   false

                FactCheckBoxSlider {
                    id:                 enableOnScreenControlCheckbox
                    Layout.fillWidth:   true
                    text:               qsTr("Enabled")
                    fact:               _gimbalControllerSettings.enableOnScreenControl
                }

                FactCheckBoxSlider {
                    Layout.fillWidth:   true
                    text:               qsTr("Click and drag")
                    fact:               _gimbalControllerSettings.clickAndDrag
                    visible:            enableOnScreenControlCheckbox.checked
                }

                LabelledFactTextField {
                    label:      qsTr("Horizontal FOV")
                    fact:       _gimbalControllerSettings.cameraHFov
                    visible:    enableOnScreenControlCheckbox.checked && !_gimbalControllerSettings.clickAndDrag.rawValue
                }

                LabelledFactTextField {
                    label:      qsTr("Vertical FOV")
                    fact:       _gimbalControllerSettings.cameraVFov
                    visible:    enableOnScreenControlCheckbox.checked && !_gimbalControllerSettings.clickAndDrag.rawValue
                }

                LabelledFactTextField {
                    label:      qsTr("Max speed")
                    fact:       _gimbalControllerSettings.cameraSlideSpeed
                    visible:    enableOnScreenControlCheckbox.checked && _gimbalControllerSettings.clickAndDrag.rawValue
                }
            }

            QGCGroupBox {
                heading:        qsTr("Zoom speed")
                showDividers:   false

                LabelledFactTextField {
                    label:      qsTr("Max speed (min zoom)")
                    fact:       _gimbalControllerSettings.zoomMaxSpeed
                }

                LabelledFactTextField {
                    label:      qsTr("Min speed (max zoom)")
                    fact:       _gimbalControllerSettings.zoomMinSpeed
                }

            }

            QGCGroupBox {
                LabelledFactTextField {
                    label:      qsTr("Joystick buttons speed:")
                    fact:       _gimbalControllerSettings.joystickButtonsSpeed
                    enabled:    joystickButtonsAvailable && _gimbalControllerSettings.userVisible
                }

                FactCheckBoxSlider {
                    Layout.fillWidth:   true
                    text:               qsTr("Show gimbal Azimuth indicator in map")
                    fact:               _gimbalControllerSettings.showAzimuthIndicatorOnMap
                }

                LabelledFactTextField {
                    label:      qsTr("Horizontal FOV")
                    fact:       _gimbalControllerSettings.cameraHFov
                    visible:    _gimbalControllerSettings.showAzimuthIndicatorOnMap.rawValue
                }

                FactCheckBoxSlider {
                    Layout.fillWidth:   true
                    text:               qsTr("Use Azimuth instead of local yaw on top toolbar indicator")
                    fact:               _gimbalControllerSettings.toolbarIndicatorShowAzimuth
                }

                FactCheckBoxSlider {
                    Layout.fillWidth:   true
                    text:               qsTr("Show Acquire/Release control button")
                    fact:               _gimbalControllerSettings.toolbarIndicatorShowAcquireReleaseControl
                }

                FactCheckBoxSlider {
                    Layout.fillWidth:   true
                    text:               qsTr("Preserve yaw lock status on tilt 90 and center commands, don't force yaw follow")
                    fact:               _gimbalControllerSettings.preserveYawLockOnPositionCommands
                }
            }
        }
    }

    Connections {
        id:                         acquirePopupConnection
        property bool isPopupOpen:  false
        target:                     gimbalController
        function onShowAcquireGimbalControlPopup() {
            if(!acquirePopupConnection.isPopupOpen){
                acquirePopupConnection.isPopupOpen = true;
                QGroundControl.showMessageDialog(
                    control,
                    qsTr("Request Gimbal Control?"),
                    qsTr("Command not sent. Another user has control of the gimbal."),
                    Dialog.Yes | Dialog.No,
                    gimbalController.acquireGimbalControl,
                    function() { acquirePopupConnection.isPopupOpen = false }
                )
            }
        }
    }
}
