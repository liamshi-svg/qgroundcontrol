import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

/// Signs the administrator in with a PIN. The default PIN has to be replaced before it signs in.
QGCPopupDialog {
    id: root

    /// Asks for the role first, shown when the application starts
    property bool chooseRole: false

    property bool _changingPin: false
    property string _defaultPin: ""
    property int _lockoutSeconds: AccessController.lockoutSecondsRemaining()

    readonly property real _fieldWidth: ScreenTools.defaultFontPixelWidth * 34

    function _submit() {
        errorLabel.text = ""
        let result
        if (_changingPin) {
            if (newPinField.text !== confirmPinField.text) {
                errorLabel.text = qsTr("The two PINs are different.")
                preventClose = true
                return
            }
            result = AccessController.changePin(_defaultPin, newPinField.text)
            if (result === AccessController.PinResult.Accepted) {
                result = AccessController.login(newPinField.text)
            }
        } else {
            result = AccessController.login(pinField.text)
        }

        if (result === AccessController.PinResult.Accepted) {
            return
        }
        preventClose = true
        switch (result) {
        case AccessController.PinResult.ChangeRequired:
            _defaultPin = pinField.text
            _changingPin = true
            newPinField.forceActiveFocus()
            break
        case AccessController.PinResult.Rejected:
            errorLabel.text = qsTr("Use at least %1 characters, and not the default PIN.").arg(AccessController.minimumPinLength)
            break
        case AccessController.PinResult.WrongPin:
            errorLabel.text = qsTr("Wrong PIN.")
            break
        }
        pinField.text = ""
        _lockoutSeconds = AccessController.lockoutSecondsRemaining()
    }

    title: _changingPin ? qsTr("Set Administrator PIN") : qsTr("Sign In")
    buttons: chooseRole ? 0 : (Dialog.Ok | Dialog.Cancel)
    acceptButtonEnabled: _changingPin ? (newPinField.text !== "" && confirmPinField.text !== "")
                                      : (pinField.text !== "" && _lockoutSeconds === 0)

    onAccepted: _submit()
    onOpened: {
        if (!chooseRole) {
            pinField.forceActiveFocus()
        }
    }

    Timer {
        interval: 1000
        repeat: true
        running: root._lockoutSeconds > 0
        onTriggered: root._lockoutSeconds = AccessController.lockoutSecondsRemaining()
    }

    ColumnLayout {
        spacing: ScreenTools.defaultFontPixelHeight / 2

        ColumnLayout {
            visible: root.chooseRole
            spacing: ScreenTools.defaultFontPixelHeight / 2

            QGCLabel {
                Layout.preferredWidth: root._fieldWidth
                text: qsTr("Choose how to use the application.")
                wrapMode: Text.WordWrap
            }

            QGCButton {
                objectName: "accessLogin_generalUserButton"
                Layout.fillWidth: true
                primary: true
                text: qsTr("General User")
                onClicked: root.close()
            }

            QGCButton {
                objectName: "accessLogin_administratorButton"
                Layout.fillWidth: true
                text: qsTr("Engineer Administrator")
                onClicked: {
                    root.chooseRole = false
                    pinField.forceActiveFocus()
                }
            }
        }

        ColumnLayout {
            visible: !root.chooseRole && !root._changingPin
            spacing: ScreenTools.defaultFontPixelHeight / 2

            QGCLabel { text: qsTr("Administrator PIN") }

            QGCTextField {
                id: pinField
                objectName: "accessLogin_pinField"
                Layout.preferredWidth: root._fieldWidth
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
                enabled: root._lockoutSeconds === 0
                onAccepted: if (root.acceptButtonEnabled) root._accept()
            }

            QGCLabel {
                Layout.preferredWidth: root._fieldWidth
                visible: AccessController.defaultPinActive
                text: qsTr("The default PIN is still in use. You will set a new one after entering it.")
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }
        }

        ColumnLayout {
            visible: root._changingPin
            spacing: ScreenTools.defaultFontPixelHeight / 2

            QGCLabel { text: qsTr("New PIN") }

            QGCTextField {
                id: newPinField
                objectName: "accessLogin_newPinField"
                Layout.preferredWidth: root._fieldWidth
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
                placeholderText: qsTr("At least %1 characters").arg(AccessController.minimumPinLength)
            }

            QGCLabel { text: qsTr("Confirm new PIN") }

            QGCTextField {
                id: confirmPinField
                objectName: "accessLogin_confirmPinField"
                Layout.preferredWidth: root._fieldWidth
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
                onAccepted: if (root.acceptButtonEnabled) root._accept()
            }
        }

        QGCLabel {
            objectName: "accessLogin_lockoutLabel"
            Layout.preferredWidth: root._fieldWidth
            visible: root._lockoutSeconds > 0
            text: qsTr("Too many wrong PINs. Try again in %1 seconds.").arg(root._lockoutSeconds)
            color: QGroundControl.globalPalette.errorText
            wrapMode: Text.WordWrap
        }

        QGCLabel {
            id: errorLabel
            objectName: "accessLogin_errorLabel"
            Layout.preferredWidth: root._fieldWidth
            visible: text !== "" && root._lockoutSeconds === 0
            color: QGroundControl.globalPalette.errorText
            wrapMode: Text.WordWrap
        }
    }
}
