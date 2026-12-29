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

    // The panels shared with the tool strip close the drop panel they are in, here the drawer
    QtObject {
        id: dropPanel

        function hide() {
            mainWindow.closeIndicatorDrawer()
        }
    }

    contentComponent: Component {
        RowLayout {
            spacing: ScreenTools.defaultFontPixelHeight

            ColumnLayout {
                Layout.alignment: Qt.AlignTop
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
                    additionalActions: actionsButton._additionalActions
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
