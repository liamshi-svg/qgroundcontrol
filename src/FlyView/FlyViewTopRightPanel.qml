import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.FactControls
import QGroundControl.Controls
import QGroundControl.FlyView
import QGroundControl.FlightMap

Rectangle {
    id:             topRightPanel
    objectName:     "flyViewTopRightPanel"
    width:          contentWidth
    height:         Math.max(contentHeight, minimumHeight)
    color:          qgcPal.toolbarBackground
    radius:         ScreenTools.defaultFontPixelHeight / 2
    visible:        !QGroundControl.videoManager.fullScreen && _multipleVehicles && _settingEnableMVPanel
    clip:           true

    property bool _settingEnableMVPanel:    QGroundControl.settingsManager.appSettings.enableMultiVehiclePanel.value
    property bool  _multipleVehicles:       QGroundControl.multiVehicleManager.vehicles.count > 1
    property var   vehicles:                QGroundControl.multiVehicleManager.vehicles
    property var   selectedVehicles:        QGroundControl.multiVehicleManager.selectedVehicles
    property real  contentWidth:            buttonsColumnLayout.implicitWidth + topRightPanelColumnLayout.anchors.margins * 2
    property real  contentHeight:           Math.min(
                                                maximumHeight,
                                                topRightPanelColumnLayout.implicitHeight + topRightPanelColumnLayout.anchors.margins * 2
                                            )
    property real  minimumHeight:           buttonsColumnLayout.implicitHeight + topRightPanelColumnLayout.anchors.margins * 2
    property real  maximumHeight

    QGCPalette { id: qgcPal }

    DeadMouseArea {
        anchors.fill:       parent
    }

    ColumnLayout {
        id:                 topRightPanelColumnLayout
        anchors.fill:       parent
        anchors.margins:    topRightPanel.color.a ? ScreenTools.defaultFontPixelHeight / 2 : 0
        spacing:            ScreenTools.defaultFontPixelWidth * 0.75

        MultiVehicleList {
            id:                    multiVehicleList
            objectName:            "multiVehicleList"
            Layout.fillWidth:      true
            Layout.fillHeight:     true

            Rectangle {
                anchors.fill: parent
                visible:      topRightPanel.height === maximumHeight

                Rectangle {
                    anchors.left:       parent.left
                    anchors.right:      parent.right
                    anchors.top:        parent.top
                    anchors.margins:    0
                    height:             1
                    color:              QGroundControl.globalPalette.borderSubtle
                }

                gradient: Gradient {
                    orientation: Gradient.Vertical
                    GradientStop { position: 0.00; color: topRightPanel.color }
                    GradientStop { position: 0.05; color: "transparent" }

                    GradientStop { position: 0.95; color: "transparent" }
                    GradientStop { position: 1.00; color: topRightPanel.color }
                }

                Rectangle {
                    anchors.left:       parent.left
                    anchors.right:      parent.right
                    anchors.bottom:     parent.bottom
                    anchors.margins:    0
                    height:             1
                    color:              QGroundControl.globalPalette.borderSubtle
                }
            }

        }

        ColumnLayout {
            id:                     buttonsColumnLayout
            objectName:             "multiVehicleButtons"
            Layout.fillWidth:       true
            spacing:                ScreenTools.defaultFontPixelHeight / 4

            RowLayout {
                Layout.fillWidth:   true

                QGCLabel {
                    Layout.fillWidth:       true
                    Layout.minimumWidth:    ScreenTools.defaultFontPixelWidth * 14
                    Layout.preferredWidth:  Layout.minimumWidth
                    elide:                  Text.ElideRight
                    text: {
                        let ids = Array.from({length: selectedVehicles.count}, (_, i) =>
                            selectedVehicles.get(i).id
                        ).sort((a, b) => a - b)
                        .join(", ")
                        return qsTr("Vehicles Selected: ") + (ids ? ids : "-")
                    }
                }

                QGCButton {
                    text:                  qsTr("Select All")
                    enabled:               multiVehicleList.selectedVehicles && multiVehicleList.selectedVehicles.count !== QGroundControl.multiVehicleManager.vehicles.count
                    onClicked:             multiVehicleList.selectAll()
                }

                QGCButton {
                    text:                  qsTr("Deselect All")
                    enabled:               multiVehicleList.selectedVehicles && multiVehicleList.selectedVehicles.count > 0
                    onClicked:             multiVehicleList.deselectAll()
                }
            }

            QGCLabel {
                text:              qsTr("Multi Vehicle Actions")
                Layout.alignment:  Qt.AlignHCenter
            }

            RowLayout {
                id:                actionRowLayout
                Layout.alignment:  Qt.AlignHCenter

                QGCButton {
                    text:                  qsTr("Arm")
                    enabled:               multiVehicleList.armAvailable()
                    onClicked:             _guidedController.confirmAction(_guidedController.actionMVArm)
                    Layout.preferredWidth: ScreenTools.defaultFontPixelHeight * 2.75
                    leftPadding:           0
                    rightPadding:          0
                }

                QGCButton {
                    text:                  qsTr("Disarm")
                    enabled:               multiVehicleList.disarmAvailable()
                    onClicked:             _guidedController.confirmAction(_guidedController.actionMVDisarm)
                    Layout.preferredWidth: ScreenTools.defaultFontPixelHeight * 2.75
                    leftPadding:           0
                    rightPadding:          0
                }

                QGCButton {
                    text:                  qsTr("Start")
                    enabled:               multiVehicleList.startAvailable()
                    onClicked:             _guidedController.confirmAction(_guidedController.actionMVStartMission)
                    Layout.preferredWidth: ScreenTools.defaultFontPixelHeight * 2.75
                    leftPadding:           0
                    rightPadding:          0
                }

                QGCButton {
                    text:                  qsTr("Pause")
                    enabled:               multiVehicleList.pauseAvailable()
                    onClicked:             _guidedController.confirmAction(_guidedController.actionMVPause)
                    Layout.preferredWidth: ScreenTools.defaultFontPixelHeight * 2.75
                    leftPadding:           0
                    rightPadding:          0
                }
            }
        }
    }
}
