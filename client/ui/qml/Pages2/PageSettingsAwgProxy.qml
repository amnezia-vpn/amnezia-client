import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import PageEnum 1.0
import Style 1.0

import "./"
import "../Controls2"
import "../Config"
import "../Components"

PageType {
    id: root

    readonly property bool isAndroid: Qt.platform.os === "android"
    readonly property bool isWindows: Qt.platform.os === "windows"

    function syncFromController() {
        enabledSwitch.checked = SettingsController.awgProxyEnabled
        hostField.textField.text = SettingsController.awgProxyHost
        portField.textField.text = SettingsController.awgProxyPort > 0 ? String(SettingsController.awgProxyPort) : "10808"
        usernameField.textField.text = SettingsController.awgProxyUsername
        passwordField.textField.text = SettingsController.awgProxyPassword
        excludedAppField.textField.text = SettingsController.awgProxyExcludedApp
        bypassAddressesField.textField.text = SettingsController.awgProxyBypassAddresses
        hostField.errorText = ""
        portField.errorText = ""
    }

    Component.onCompleted: {
        syncFromController()
    }

    SmartScroll {
        id: smartScroll
        flickable: flickable
    }

    FlickableType {
        id: flickable

        anchors.top: parent.top
        anchors.bottom: buttons.top
        anchors.bottomMargin: 16

        contentHeight: content.implicitHeight

        ColumnLayout {
            id: content

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right

            spacing: 0

            NavigationBarType {
                Layout.fillWidth: true

                title: qsTr("AmneziaWG SOCKS5 proxy")
                description: qsTr("Forward AmneziaWG UDP packets through a SOCKS5 proxy with UDP Associate")
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.bottomMargin: 24

                spacing: 12

                ListItemType {
                    id: enabledRow

                    Layout.fillWidth: true

                    text: qsTr("Use SOCKS5 proxy")
                    subtitle: qsTr("Applies to AmneziaWG connections on this device")

                    onClicked: {
                        enabledSwitch.toggle()
                    }

                    SwitchType {
                        id: enabledSwitch

                        focusPolicy: Qt.NoFocus
                    }
                }

                TextFieldType {
                    id: hostField

                    Layout.fillWidth: true

                    enabled: enabledSwitch.checked
                    headerText: qsTr("Proxy host")
                    placeholderText: "127.0.0.1"

                    textField.onActiveFocusChanged: {
                        if (textField.activeFocus) {
                            smartScroll.scrollToItem(hostField)
                        }
                    }
                }

                TextFieldType {
                    id: portField

                    Layout.fillWidth: true

                    enabled: enabledSwitch.checked
                    headerText: qsTr("Proxy port")
                    placeholderText: "10808"
                    textField.maximumLength: 5
                    textField.validator: IntValidator { bottom: 1; top: 65535 }

                    textField.onActiveFocusChanged: {
                        if (textField.activeFocus) {
                            smartScroll.scrollToItem(portField)
                        }
                    }
                }

                TextFieldType {
                    id: usernameField

                    Layout.fillWidth: true

                    enabled: enabledSwitch.checked
                    headerText: qsTr("Username (optional)")

                    textField.onActiveFocusChanged: {
                        if (textField.activeFocus) {
                            smartScroll.scrollToItem(usernameField)
                        }
                    }
                }

                TextFieldType {
                    id: passwordField

                    Layout.fillWidth: true

                    enabled: enabledSwitch.checked
                    headerText: qsTr("Password (optional)")
                    passwordToggle: true

                    textField.onActiveFocusChanged: {
                        if (textField.activeFocus) {
                            smartScroll.scrollToItem(passwordField)
                        }
                    }
                }

                TextFieldType {
                    id: excludedAppField

                    Layout.fillWidth: true

                    enabled: enabledSwitch.checked
                    headerText: root.isAndroid
                                ? qsTr("Excluded proxy app packages")
                                : qsTr("Excluded proxy executable (optional)")
                    helperText: root.isAndroid
                                ? qsTr("Comma-separated packages excluded from VPN to prevent routing loops")
                                : qsTr("Full path to local proxy executable to bypass VPN (e.g. C:\\path\\to\\proxy.exe)")
                    placeholderText: root.isAndroid ? "com.example.proxy" : ""

                    textField.onActiveFocusChanged: {
                        if (textField.activeFocus) {
                            smartScroll.scrollToItem(excludedAppField)
                        }
                    }
                }

                TextFieldType {
                    id: bypassAddressesField

                    Layout.fillWidth: true

                    visible: root.isWindows
                    enabled: enabledSwitch.checked
                    headerText: qsTr("Bypass upstream IPs/CIDRs (optional)")
                    helperText: qsTr("Comma-separated IPs or CIDRs excluded from VPN routing and kill switch")

                    textField.onActiveFocusChanged: {
                        if (textField.activeFocus) {
                            smartScroll.scrollToItem(bypassAddressesField)
                        }
                    }
                }
            }
        }
    }

    ColumnLayout {
        id: buttons

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.bottomMargin: 8 + PageController.safeAreaBottomMargin

        spacing: 12

        ButtonType {
            id: restoreDefaultButton

            Layout.fillWidth: true

            variant: ButtonType.Secondary
            text: qsTr("Restore default")

            onClicked: {
                SettingsController.resetAwgProxySettings()
                root.syncFromController()
                PageController.showNotificationMessage(qsTr("Settings have been reset"))
            }
        }

        ButtonType {
            id: saveButton

            Layout.fillWidth: true

            text: qsTr("Save")

            onClicked: {
                var host = hostField.textField.text.trim()
                var port = parseInt(portField.textField.text.trim(), 10)

                hostField.errorText = ""
                portField.errorText = ""

                if (enabledSwitch.checked) {
                    if (host === "") {
                        hostField.errorText = qsTr("Proxy host cannot be empty")
                        return
                    }
                    if (isNaN(port) || port < 1 || port > 65535) {
                        portField.errorText = qsTr("Port must be between 1 and 65535")
                        return
                    }
                } else if (isNaN(port) || port < 1 || port > 65535) {
                    port = 10808
                }

                SettingsController.saveAwgProxySettings(
                    enabledSwitch.checked,
                    host,
                    port,
                    usernameField.textField.text,
                    passwordField.textField.text,
                    excludedAppField.textField.text.trim(),
                    bypassAddressesField.textField.text.trim()
                )
                PageController.showNotificationMessage(qsTr("Settings saved"))
            }
        }
    }
}
