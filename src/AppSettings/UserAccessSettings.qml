import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

/// Lets the administrator choose what the general user can open. Changes are saved immediately.
SettingsPage {
    id: root

    property var _groups: []
    property int _revision: 0

    function _analyzeInterfaces() {
        return QGroundControl.corePlugin.analyzePages.map(function(page) {
            return { id: AccessController.analyzePageInterface(page.url), title: page.title }
        })
    }

    function _settingsInterfaces() {
        let interfaces = []
        for (let i = 0; i < settingsPagesModel.count; i++) {
            const page = settingsPagesModel.get(i)
            if (page.name === "Divider" || page.nameKey === "User Access" || page.nameKey === "Civil Airspace" ||
                    (typeof page.pageVisible === "function" && !page.pageVisible())) {
                continue
            }
            interfaces.push({ id: AccessController.settingsPageInterface(page.nameKey), title: page.name })
        }
        return interfaces
    }

    objectName: "settingsPage_UserAccess"

    SettingsPagesModel { id: settingsPagesModel }

    Connections {
        target: AccessController
        function onOperatorAccessChanged() { root._revision++ }
    }

    Component.onCompleted: {
        _groups = [
            { heading: qsTr("Main Screens"), interfaces: AccessController.mainInterfaces },
            { heading: qsTr("Vehicle Configuration"), interfaces: AccessController.vehicleInterfaces },
            { heading: qsTr("Analyze Tools"), interfaces: _analyzeInterfaces() },
            { heading: qsTr("Application Settings"), interfaces: _settingsInterfaces() }
        ]
    }

    QGCGroupBox {
        Layout.fillWidth: true
        heading: qsTr("Administrator Sign-In")
        headingDescription: qsTr("Use this option only on a device you trust. Signing out clears the remembered sign-in.")

        QGCCheckBoxSlider {
            objectName: "userAccess_rememberAdministrator"
            Layout.fillWidth: true
            text: qsTr("Keep administrator signed in")
            checked: AccessController.rememberAdministrator
            onClicked: {
                if (!AccessController.setRememberAdministrator(checked)) {
                    settingsStatus.text = qsTr("Could not save the sign-in preference.")
                } else {
                    settingsStatus.text = ""
                }
                checked = Qt.binding(() => AccessController.rememberAdministrator)
            }
        }
    }

    QGCGroupBox {
        Layout.fillWidth: true
        heading: qsTr("Sign-In Cover Photo")

        Flow {
            Layout.fillWidth: true
            spacing: ScreenTools.defaultFontPixelWidth

            QGCButton {
                objectName: "userAccess_chooseLoginCover"
                text: qsTr("Choose photo")
                onClicked: coverFileDialog.open()
            }

            QGCButton {
                objectName: "userAccess_resetLoginCover"
                enabled: AccessController.loginCover.toString() !== "qrc:/res/LoginCover.jpg"
                text: qsTr("Restore default photo")
                onClicked: settingsStatus.text = AccessController.resetLoginCover()
                    ? qsTr("Default photo restored.") : qsTr("Could not restore the default photo.")
            }
        }
    }

    QGCLabel {
        id: settingsStatus
        Layout.fillWidth: true
        visible: text !== ""
        wrapMode: Text.WordWrap
    }

    FileDialog {
        id: coverFileDialog
        title: qsTr("Choose sign-in cover photo")
        nameFilters: [qsTr("Photos (*.jpg *.jpeg *.png *.webp)")]
        onAccepted: settingsStatus.text = AccessController.setLoginCover(selectedFile)
            ? qsTr("Cover photo saved.") : qsTr("Could not read or save the photo.")
    }

    QGCGroupBox {
        Layout.fillWidth: true
        heading: qsTr("General User Access")
        headingDescription: qsTr("Select what a general user can open. The Fly view is always available. Changes are saved immediately.")

        QGCButton {
            objectName: "userAccess_resetButton"
            text: qsTr("Restore Defaults")
            onClicked: AccessController.resetOperatorAccess()
        }
    }

    Repeater {
        model: root._groups

        QGCGroupBox {
            id: groupBox

            required property var modelData

            Layout.fillWidth: true
            heading: modelData.heading

            Repeater {
                model: groupBox.modelData.interfaces

                QGCCheckBoxSlider {
                    id: accessSwitch

                    required property var modelData

                    function _allowed() {
                        void root._revision
                        return AccessController.operatorCanAccess(accessSwitch.modelData.id)
                    }

                    objectName: "userAccess_" + modelData.id
                    Layout.fillWidth: true
                    text: modelData.title
                    checked: _allowed()
                    onClicked: {
                        AccessController.setOperatorAccess(accessSwitch.modelData.id, checked)
                        // The click replaced the binding, which Restore Defaults relies on
                        checked = Qt.binding(_allowed)
                    }
                }
            }
        }
    }

    QGCGroupBox {
        Layout.fillWidth: true
        heading: qsTr("Administrator PIN")

        QGCTextField {
            id: currentPinField
            objectName: "userAccess_currentPinField"
            Layout.fillWidth: true
            placeholderText: qsTr("Current PIN")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
        }

        QGCTextField {
            id: newPinField
            objectName: "userAccess_newPinField"
            Layout.fillWidth: true
            placeholderText: qsTr("New PIN (at least %1 characters)").arg(AccessController.minimumPinLength)
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
        }

        QGCTextField {
            id: confirmPinField
            objectName: "userAccess_confirmPinField"
            Layout.fillWidth: true
            placeholderText: qsTr("Confirm new PIN")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
        }

        QGCButton {
            objectName: "userAccess_changePinButton"
            text: qsTr("Change PIN")
            enabled: currentPinField.text !== "" && newPinField.text !== "" && confirmPinField.text !== ""
            onClicked: {
                if (newPinField.text !== confirmPinField.text) {
                    pinStatusLabel.text = qsTr("The two PINs are different.")
                    return
                }
                switch (AccessController.changePin(currentPinField.text, newPinField.text)) {
                case AccessController.PinResult.Accepted:
                    pinStatusLabel.text = qsTr("PIN changed.")
                    break
                case AccessController.PinResult.Rejected:
                    pinStatusLabel.text = qsTr("Use at least %1 characters, and not the default PIN.").arg(AccessController.minimumPinLength)
                    return
                case AccessController.PinResult.LockedOut:
                    pinStatusLabel.text = qsTr("Too many wrong PINs. Try again in %1 seconds.").arg(AccessController.lockoutSecondsRemaining())
                    return
                default:
                    pinStatusLabel.text = qsTr("Wrong PIN.")
                    return
                }
                currentPinField.text = ""
                newPinField.text = ""
                confirmPinField.text = ""
            }
        }

        QGCLabel {
            id: pinStatusLabel
            objectName: "userAccess_pinStatusLabel"
            Layout.fillWidth: true
            visible: text !== ""
            wrapMode: Text.WordWrap
        }
    }
}
