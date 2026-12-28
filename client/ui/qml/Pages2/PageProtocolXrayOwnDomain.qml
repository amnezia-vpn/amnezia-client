import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import "../Controls2"
import "../Config"

PageType {
    id: root

    property string presetId
    property string checkedDomain

    readonly property string domain: domainField.textField.text.trim()
    readonly property bool checking: root.checkedDomain !== ""

    backAction: function() {
        root.checkedDomain = ""
        PageController.closePage()
    }

    function checkDomain() {
        if (root.domain === "" || root.checking) {
            return
        }
        domainField.errorText = ""
        root.checkedDomain = root.domain
        InstallController.checkDomain(ServersUiController.processedServerId, root.checkedDomain)
    }

    Connections {
        target: InstallController

        function onDomainChecked(domain, errorMessage) {
            if (domain !== root.checkedDomain) {
                return
            }
            root.checkedDomain = ""
            if (errorMessage !== "") {
                domainField.errorText = errorMessage
                return
            }
            XraySettingsModel.selectPresetWithDomain(root.presetId, domain)
            PageController.closePage()
            PageController.closePage()
        }
    }

    FlickableType {
        id: flickable

        anchors.top: parent.top
        anchors.bottom: checkButton.top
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

                title: qsTr("Own domain")
            }

            TextFieldType {
                id: domainField

                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                headerText: qsTr("Domain")
                helperText: qsTr("The domain must point to this server's IP address")

                textField.maximumLength: 253
                textField.readOnly: root.checking
                textField.onAccepted: root.checkDomain()
            }
        }
    }

    ButtonType {
        id: checkButton

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.bottomMargin: 8 + PageController.safeAreaBottomMargin + GC.keyboardHeight(root.height)

        enabled: root.domain !== "" && !root.checking
        loading: root.checking
        text: qsTr("Check domain")

        onClicked: root.checkDomain()
    }
}
