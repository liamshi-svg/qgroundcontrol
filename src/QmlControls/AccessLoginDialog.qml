import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

import QGroundControl
import QGroundControl.Controls

/// Signs the administrator in with a PIN. The default PIN has to be replaced before it signs in.
Popup {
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
            close()
            return
        }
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

    property int _previousVisibility: Window.Windowed
    readonly property bool _canSubmit: _changingPin ? (newPinField.text !== "" && confirmPinField.text !== "")
                                                    : (pinField.text !== "" && _lockoutSeconds === 0)
    readonly property real _spacing: ScreenTools.defaultFontPixelHeight * 0.65
    readonly property real _cardPadding: _spacing * 2

    parent: Overlay.overlay
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    focus: true
    closePolicy: chooseRole ? Popup.NoAutoClose : Popup.CloseOnEscape

    onAboutToShow: {
        _previousVisibility = mainWindow.visibility
        mainWindow.accessLoginVisible = true
        if (!ScreenTools.isMobile && !ScreenTools.isFakeMobile && _previousVisibility !== Window.FullScreen) {
            mainWindow.showFullScreen()
        }
    }

    onOpened: {
        if (!chooseRole) {
            pinField.forceActiveFocus()
        }
    }

    onClosed: {
        Qt.inputMethod.hide()
        if (!ScreenTools.isMobile && !ScreenTools.isFakeMobile && _previousVisibility !== Window.FullScreen) {
            mainWindow.visibility = _previousVisibility
        }
        mainWindow.accessLoginVisible = false
        destroy()
    }

    background: Rectangle {
        color: "#101923"

        Image {
            anchors.fill: parent
            source: AccessController.loginCover
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: false
        }

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: "#28101a26" }
                GradientStop { position: 1; color: "#99203044" }
            }
        }
    }


    Timer {
        interval: 1000
        repeat: true
        running: root._lockoutSeconds > 0
        onTriggered: root._lockoutSeconds = AccessController.lockoutSecondsRemaining()
    }

    contentItem: ScrollView {
        id: loginScroll
        clip: true
        contentWidth: availableWidth
        contentHeight: Math.max(availableHeight, card.height + root._cardPadding * 2)
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        Item {
            width: loginScroll.availableWidth
            height: loginScroll.contentHeight

            Rectangle {
                id: card
                anchors.centerIn: parent
                width: Math.min(root._fieldWidth + root._cardPadding * 2, parent.width - root._spacing * 2)
                height: form.implicitHeight + root._cardPadding * 2
                radius: ScreenTools.defaultBorderRadius
                color: QGroundControl.globalPalette.windowCard
                border.color: QGroundControl.globalPalette.borderSubtle

                ColumnLayout {
                    id: form
                    width: card.width - root._cardPadding * 2
                    x: root._cardPadding
                    y: root._cardPadding
                    spacing: root._spacing

                    QGCLabel {
                        Layout.fillWidth: true
                        text: QGroundControl.appDisplayName
                        font.pointSize: ScreenTools.smallFontPointSize
                        font.bold: true
                        color: QGroundControl.globalPalette.textSecondary
                    }

                    QGCLabel {
                        objectName: "popupDialog_title"
                        Layout.fillWidth: true
                        text: root._changingPin ? qsTr("Set Administrator PIN") : qsTr("Sign In")
                        font.pointSize: ScreenTools.largeFontPointSize
                        font.bold: true
                        wrapMode: Text.WordWrap
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: root.chooseRole
                        spacing: ScreenTools.defaultFontPixelHeight / 2

                        QGCLabel {
                            Layout.fillWidth: true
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
                        Layout.fillWidth: true
                        visible: !root.chooseRole && !root._changingPin
                        spacing: ScreenTools.defaultFontPixelHeight / 2

                        QGCLabel { text: qsTr("Administrator PIN") }

                        QGCTextField {
                            id: pinField
                            objectName: "accessLogin_pinField"
                            Layout.fillWidth: true
                            echoMode: TextInput.Password
                            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
                            enabled: root._lockoutSeconds === 0
                            onAccepted: if (root._canSubmit) root._submit()
                        }

                        QGCLabel {
                            Layout.fillWidth: true
                            visible: AccessController.defaultPinActive
                            text: qsTr("The default PIN is still in use. You will set a new one after entering it.")
                            font.pointSize: ScreenTools.smallFontPointSize
                            wrapMode: Text.WordWrap
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: root._changingPin
                        spacing: ScreenTools.defaultFontPixelHeight / 2

                        QGCLabel { text: qsTr("New PIN") }

                        QGCTextField {
                            id: newPinField
                            objectName: "accessLogin_newPinField"
                            Layout.fillWidth: true
                            echoMode: TextInput.Password
                            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
                            placeholderText: qsTr("At least %1 characters").arg(AccessController.minimumPinLength)
                        }

                        QGCLabel { text: qsTr("Confirm new PIN") }

                        QGCTextField {
                            id: confirmPinField
                            objectName: "accessLogin_confirmPinField"
                            Layout.fillWidth: true
                            echoMode: TextInput.Password
                            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
                            onAccepted: if (root._canSubmit) root._submit()
                        }
                    }

                    QGCLabel {
                        objectName: "accessLogin_lockoutLabel"
                        Layout.fillWidth: true
                        visible: root._lockoutSeconds > 0
                        text: qsTr("Too many wrong PINs. Try again in %1 seconds.").arg(root._lockoutSeconds)
                        color: QGroundControl.globalPalette.errorText
                        wrapMode: Text.WordWrap
                    }

                    QGCLabel {
                        id: errorLabel
                        objectName: "accessLogin_errorLabel"
                        Layout.fillWidth: true
                        visible: text !== "" && root._lockoutSeconds === 0
                        color: QGroundControl.globalPalette.errorText
                        wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: !root.chooseRole
                        spacing: root._spacing

                        QGCButton {
                            objectName: "popupDialog_rejectButton"
                            Layout.fillWidth: true
                            text: qsTr("Cancel")
                            onClicked: root.close()
                        }

                        QGCButton {
                            objectName: "popupDialog_acceptButton"
                            Layout.fillWidth: true
                            text: qsTr("Sign In")
                            primary: true
                            enabled: root._canSubmit
                            onClicked: root._submit()
                        }
                    }
                }
            }
        }
    }
}
