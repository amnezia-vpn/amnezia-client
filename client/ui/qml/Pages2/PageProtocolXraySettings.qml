import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import PageEnum 1.0
import ProtocolEnum 1.0
import Style 1.0

import "./"
import "../Controls2"
import "../Controls2/TextTypes"
import "../Config"
import "../Components"

PageType {
    id: root

    property int peopleWithAccess: 0
    property bool shareAfterSave: false
    property bool returnsToInvalidField: false
    readonly property bool canShareAgain: root.peopleWithAccess > 0 && !SettingsController.isOnTv()

    focusOnActivation: false

    backAction: function() {
        if (XraySettingsModel.hasUnsavedChanges) {
            discardDialog.open()
            return
        }
        PageController.closePage()
    }

    function syncText(textField, value) {
        if (textField.text !== value) {
            textField.text = value
        }
    }

    function save() {
        const errors = XraySettingsModel.validationErrors()
        console.log("[XrayUI][Settings] save clicked, errors", errors.length, "preset", XraySettingsModel.presetId)
        if (errors.length > 0) {
            PageController.showErrorMessage(errors.join("\n"))
            return
        }
        if (ConnectionController.isConnected && ServersUiController.serverDefaultContainer(ServersUiController.defaultServerId) === ServersUiController.processedContainerIndex) {
            console.log("[XrayUI][Settings] save blocked: active connection")
            PageController.showNotificationMessage(qsTr("Unable change settings while there is an active connection"))
            return
        }

        root.shareAfterSave = false
        if (XraySettingsModel.touchesServer()) {
            PageController.showBusyIndicator(true)
            InstallController.checkXrayServer(ServersUiController.processedServerId, ServersUiController.processedContainerIndex)
        } else {
            InstallController.updateServerConfig(ServersUiController.processedServerId, ServersUiController.processedContainerIndex, ProtocolEnum.Xray, false)
        }
    }

    function saveToServer() {
        console.log("[XrayUI][Settings] save to server confirmed, port", XraySettingsModel.port)
        root.shareAfterSave = root.canShareAgain
        root.updateServer(false)
    }

    function updateServer(acceptKeyLoss) {
        PageController.goToPage(PageEnum.PageSetupWizardInstalling)
        InstallController.updateServerConfig(ServersUiController.processedServerId, ServersUiController.processedContainerIndex, ProtocolEnum.Xray, !root.shareAfterSave, acceptKeyLoss)
    }

    function takeFromServer() {
        console.log("[XrayUI][Settings] take settings from server")
        PageController.showBusyIndicator(true)
        InstallController.takeXrayServerConfig(ServersUiController.processedServerId, ServersUiController.processedContainerIndex)
    }

    StackView.onActivated: {
        if (!root.returnsToInvalidField) {
            return
        }
        root.returnsToInvalidField = false
        const field = XraySettingsModel.serverNameValid ? portField : serverNameField
        field.textField.forceActiveFocus()
    }

    Component.onCompleted: console.log("[XrayUI][Settings] opened, preset", XraySettingsModel.presetId, "edited", XraySettingsModel.presetEdited, "port", XraySettingsModel.port, "unsaved", XraySettingsModel.hasUnsavedChanges)
    Component.onDestruction: console.log("[XrayUI][Settings] closed, unsaved", XraySettingsModel.hasUnsavedChanges)

    Connections {
        target: XraySettingsModel

        function onInvalidFieldRequested() {
            root.returnsToInvalidField = true
        }

        function onChanged() {
            root.syncText(serverNameField.textField, XraySettingsModel.serverName)
            root.syncText(portField.textField, XraySettingsModel.port)
            console.log("[XrayUI][Settings] model changed, preset", XraySettingsModel.presetId, "edited", XraySettingsModel.presetEdited, "port", XraySettingsModel.port, "unsaved", XraySettingsModel.hasUnsavedChanges)
        }
    }

    Connections {
        target: InstallController

        function onXrayServerChecked(settingsDiffer, peopleWithAccess) {
            console.log("[XrayUI][Settings] server checked, settings differ", settingsDiffer, "people with access", peopleWithAccess)
            PageController.showBusyIndicator(false)
            root.peopleWithAccess = peopleWithAccess
            if (settingsDiffer) {
                serverChangedDialog.open()
            } else {
                saveDialog.open()
            }
        }

        function onXrayServerUnreadable() {
            console.log("[XrayUI][Settings] server settings unreadable")
            PageController.showBusyIndicator(false)
            root.peopleWithAccess = 0
            recreateDialog.open()
        }

        function onUpdateContainerFinished() {
            PageController.showBusyIndicator(false)
            if (root.shareAfterSave) {
                PageController.goToPageShare(ServersUiController.processedServerId, ServersUiController.processedContainerIndex)
            }
        }

        function onXrayKeyMigrationNeedsConfirm(message) {
            console.log("[XrayUI][Settings] key migration confirmation requested")
            PageController.closePage()
            Dialogs.askQuestion(
                qsTr("Recreate XRay with new keys?"),
                message,
                qsTr("Continue"),
                qsTr("Cancel"),
                function() {
                    console.log("[XrayUI][Settings] key migration accepted")
                    root.updateServer(true)
                },
                function() {
                    console.log("[XrayUI][Settings] key migration declined")
                })
        }
    }

    AlertDialogType {
        id: saveDialog

        headerText: qsTr("Save settings?")
        descriptionText: {
            const sentences = [qsTr("The server configuration will be updated")]
            if (root.peopleWithAccess > 0) {
                sentences.push(qsTr("Everyone you shared this connection with will lose access, that is %n person(s) now", "", root.peopleWithAccess))
            }
            if (root.canShareAgain) {
                sentences.push(qsTr("Then “Share” will open so that you can give access again"))
            }
            return sentences.join(". ")
        }
        confirmButtonText: qsTr("Save")

        onOpened: console.log("[XrayUI][Settings] save dialog opened")
        onConfirmed: root.saveToServer()
    }

    AlertDialogType {
        id: serverChangedDialog

        headerText: qsTr("The server has different settings")
        descriptionText: root.peopleWithAccess > 0
                         ? qsTr("They were changed from another device or on the server itself. “Save mine” will erase them, and everyone you shared this connection with will lose access, that is %n person(s) now. “Take from server” will erase your edits", "", root.peopleWithAccess)
                         : qsTr("They were changed from another device or on the server itself. “Save mine” will erase them. “Take from server” will erase your edits")
        cancelButtonText: qsTr("Take from server")
        confirmButtonText: qsTr("Save mine")

        onOpened: console.log("[XrayUI][Settings] server changed dialog opened")
        onRejected: root.takeFromServer()
        onConfirmed: root.saveToServer()
    }

    AlertDialogType {
        id: recreateDialog

        headerText: qsTr("Recreate XRay?")
        descriptionText: qsTr("XRay on the server is stopped or its configuration is damaged. XRay will be recreated with your settings. Everyone you shared this connection with will lose access, share it again afterwards")
        confirmButtonText: qsTr("Recreate")

        onOpened: console.log("[XrayUI][Settings] recreate dialog opened")
        onConfirmed: root.saveToServer()
    }

    XrayDiscardDialog {
        id: discardDialog

        onConfirmed: PageController.closePage()
    }

    XrayFingerprintSheet {
        id: fingerprintSheet

        parent: root
    }

    SmartScroll {
        id: smartScroll

        flickable: flickable
    }

    AlertDialogType {
        id: resetDialog

        headerText: qsTr("Reset settings?")
        descriptionText: qsTr("XRay settings will return to their defaults. To apply them, press “Save”")
        confirmButtonText: qsTr("Reset")

        onOpened: console.log("[XrayUI][Settings] reset dialog opened")
        onConfirmed: {
            console.log("[XrayUI][Settings] reset confirmed, preset", XraySettingsModel.presetId)
            XraySettingsModel.resetToPreset()
        }
    }

    FlickableType {
        id: flickable

        anchors.top: parent.top
        anchors.bottom: buttons.top
        anchors.bottomMargin: 24

        contentHeight: content.implicitHeight

        ColumnLayout {
            id: content

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right

            spacing: 0

            NavigationBarType {
                Layout.fillWidth: true

                title: qsTr("XRay VLESS settings")
            }

            LinkButtonType {
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                size: LinkButtonType.Medium
                horizontalPadding: 14
                verticalPadding: 8

                text: qsTr("More about settings")

                onClicked: {
                    console.log("[XrayUI][Settings] more about settings clicked")
                    Qt.openUrlExternally("https://docs.amnezia.org")
                }
            }

            ListGroupType {
                Layout.fillWidth: true
                Layout.topMargin: 24
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                ListItemType {
                    Layout.fillWidth: true

                    showSeparator: false
                    text: qsTr("Preset")
                    subtitle: XraySettingsModel.presetSummary
                    trailingIconSource: "qrc:/images/controls/chevron-right.svg"

                    onClicked: {
                        console.log("[XrayUI][Settings] preset row clicked")
                        PageController.goToPage(PageEnum.PageProtocolXrayPresets)
                    }
                }
            }

            TextFieldType {
                id: serverNameField

                Layout.fillWidth: true
                Layout.topMargin: 24
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                headerText: XraySettingsModel.usesOwnDomain ? qsTr("Domain") : qsTr("Masking site")
                checkEmptyText: true

                textField.text: XraySettingsModel.serverName
                textField.maximumLength: 253
                textField.onTextEdited: XraySettingsModel.serverName = textField.text
                textField.onEditingFinished: {
                    if (textField.text !== "" && !XraySettingsModel.serverNameValid) {
                        serverNameField.errorText = qsTr("Enter a valid domain name")
                    }
                }
                textField.onActiveFocusChanged: {
                    if (textField.activeFocus) {
                        smartScroll.scrollToItem(serverNameField)
                    }
                }
            }

            TextFieldType {
                id: portField

                Layout.fillWidth: true
                Layout.topMargin: 16
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                headerText: qsTr("Port")
                checkEmptyText: true

                textField.text: XraySettingsModel.port
                textField.maximumLength: 5
                textField.inputMethodHints: Qt.ImhDigitsOnly
                textField.validator: RegularExpressionValidator { regularExpression: /[0-9]*/ }
                textField.onTextEdited: XraySettingsModel.port = textField.text
                textField.onEditingFinished: {
                    if (textField.text !== "" && !XraySettingsModel.portValid) {
                        portField.errorText = qsTr("Enter a port from 1 to 65535")
                    }
                }
                textField.onActiveFocusChanged: {
                    if (textField.activeFocus) {
                        smartScroll.scrollToItem(portField)
                    }
                }
            }

            ListGroupType {
                Layout.fillWidth: true
                Layout.topMargin: 24
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                ListItemType {
                    Layout.fillWidth: true

                    text: qsTr("Browser fingerprint")
                    subtitle: XraySettingsModel.fingerprint
                    trailingIconSource: "qrc:/images/controls/chevron-right.svg"

                    onClicked: fingerprintSheet.open()
                }

                ListItemType {
                    Layout.fillWidth: true

                    showSeparator: false
                    text: qsTr("Edit config")
                    subtitle: "server.json · " + qsTr("for advanced users")
                    trailingIconSource: "qrc:/images/controls/chevron-right.svg"

                    onClicked: {
                        console.log("[XrayUI][Settings] edit config clicked")
                        XraySettingsModel.openEditor()
                        PageController.goToPage(PageEnum.PageProtocolXrayConfigEditor)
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
            Layout.fillWidth: true

            enabled: XraySettingsModel.hasUnsavedChanges && XraySettingsModel.serverNameValid && XraySettingsModel.portValid
            text: qsTr("Save")

            onClicked: {
                forceActiveFocus()
                root.save()
            }
        }

        ButtonType {
            Layout.fillWidth: true

            variant: ButtonType.Secondary
            text: qsTr("Reset settings")

            onClicked: {
                console.log("[XrayUI][Settings] reset clicked, preset", XraySettingsModel.presetId)
                resetDialog.open()
            }
        }
    }
}
