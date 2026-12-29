import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls
import QGroundControl.Toolbar
import QGroundControl.Viewer3D

/// Behind the logo: the less frequent flight actions, then the views.
ToolIndicatorPage {
    id: root

    readonly property var _guidedController: globals.guidedControllerFlyView
    readonly property var _vehicle: QGroundControl.multiVehicleManager.activeVehicle

    // The action the button beside the primary action offers already
    readonly property int _actionOnScreen: {
        if (_guidedController.showPause) {
            return _guidedController.actionPause
        }
        return _guidedController.showStartMission ? _guidedController.actionStartMission
                                                  : _guidedController.actionContinueMission
    }

    // The panels shared with the tool strip close the drop panel they are in, here the drawer
    QtObject {
        id: dropPanel

        function hide() {
            mainWindow.closeIndicatorDrawer()
        }
    }

    contentComponent: Component {
        RowLayout {
            spacing: 0

            ColumnLayout {
                Layout.alignment: Qt.AlignTop
                Layout.rightMargin: implicitWidth > 0 ? ScreenTools.defaultFontPixelHeight : 0
                spacing: ScreenTools.defaultFontPixelHeight / 2
                visible: !!root._vehicle || viewer3DButton.visible

                QGCButton {
                    objectName: "flyViewMenu_landButton"
                    Layout.fillWidth: true
                    text: root._guidedController.landTitle
                    visible: root._guidedController.takeoffLandSlotShowsLand
                    enabled: root._guidedController.showLand
                    onClicked: {
                        dropPanel.hide()
                        root._guidedController.closeAll()
                        root._guidedController.confirmAction(root._guidedController.actionLand)
                    }
                }

                FlyViewAdditionalActionsPanel {
                    Layout.fillWidth: true
                    additionalActions: ({
                        model: actionsButton._additionalActions.model.filter(
                            (entry) => entry.action !== root._actionOnScreen)
                    })
                    mavlinkActions: actionsButton._mavlinkActions.actions
                    customActions: actionsButton._customActions
                }

                FlyViewGripperDropPanel {
                    Layout.fillWidth: true
                    visible: gripperButton.visible
                }

                QGCButton {
                    id: viewer3DButton
                    Layout.fillWidth: true
                    text: QGCViewer3DManager.displayMode === QGCViewer3DManager.View3D ? qsTr("Close 3D View")
                                                                                     : qsTr("3D View")
                    visible: QGroundControl.settingsManager.viewer3DSettings.enabled.rawValue
                    onClicked: {
                        dropPanel.hide()
                        QGCViewer3DManager.setDisplayMode(
                            QGCViewer3DManager.displayMode === QGCViewer3DManager.View3D ? QGCViewer3DManager.Map
                                                                                       : QGCViewer3DManager.View3D)
                    }
                }

                FlyViewAdditionalActionsButton {
                    id: actionsButton
                }

                FlyViewGripperButton {
                    id: gripperButton
                }
            }

            SelectViewDropdown {
                Layout.alignment: Qt.AlignTop
            }
        }
    }
}
