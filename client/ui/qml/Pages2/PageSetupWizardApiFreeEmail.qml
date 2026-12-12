import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import PageEnum 1.0
import ErrorCode 1.0
import Style 1.0

import "./"
import "../Controls2"
import "../Controls2/TextTypes"
import "../Config"
import "../Components"

PageType {
    id: root

    initialFocusItem: emailField.textField

    property string email: ""

    function runBusy(action) {
        PageController.showBusyIndicator(true)
        Qt.callLater(function() {
            action()
            PageController.showBusyIndicator(false)
        })
    }

    function submit() {
        var value = emailField.textField.text.trim()
        if (value.length === 0 || value.indexOf("@") < 0) {
            PageController.showNotificationMessage(qsTr("Enter a valid email address"))
            return
        }
        root.email = value
        root.runBusy(function() {
            SubscriptionUiController.requestFreeEmailCode(value)
        })
    }

    function openSupport() {
        if (ApiAccountInfoModel.getEmailLink() !== "") {
            PageController.goToPage(PageEnum.PageSettingsApiSupport)
            return
        }
        Qt.openUrlExternally("mailto:support@amnezia.org")
    }

    Connections {
        target: SubscriptionUiController
        enabled: root.visible

        function onFreeEmailCodeSent(retryAfterSec) {
            PageController.goToPage(PageEnum.PageSetupWizardApiFreeCode)
        }

        function onFreeAccountLoginFailed(errorCode, retryAfterSec) {
            if (errorCode === ErrorCode.ApiRateLimitError && retryAfterSec > 0) {
                PageController.showErrorMessage(qsTr("Too many requests. Try again in %1 s").arg(retryAfterSec))
                return
            }
            PageController.showErrorMessage(errorCode)
        }
    }

    FlickableType {
        id: flick

        anchors.top: parent.top
        anchors.bottom: bottomBar.top

        contentHeight: scrollColumn.implicitHeight + 16

        ColumnLayout {
            id: scrollColumn

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right

            spacing: 0

            NavigationBarType {
                Layout.fillWidth: true

                title: qsTr("Sign in or sign up")
                description: qsTr("Enter your email to sign in or create an account")
            }

            TextFieldType {
                id: emailField

                Layout.fillWidth: true
                Layout.topMargin: 16
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                headerText: qsTr("Email")
                textField.placeholderText: qsTr("Enter your email")
                textField.inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText

                textField.onAccepted: root.submit()
            }
        }
    }

    BottomBarType {
        id: bottomBar

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        TermsAndPrivacyText {
            Layout.fillWidth: true

            visible: !(Qt.platform.os === "ios" || IsMacOsNeBuild)

            termsUrl: String(ApiServicesModel.getSelectedServiceData("termsOfUseUrl"))
            privacyUrl: String(ApiServicesModel.getSelectedServiceData("privacyPolicyUrl"))
        }

        TermsAndPrivacyText {
            Layout.fillWidth: true

            visible: (Qt.platform.os === "ios" || IsMacOsNeBuild)

            termsUrl: "https://www.apple.com/legal/internet-services/itunes/dev/stdeula/"
            privacyUrl: LanguageUiController.getCurrentSiteUrl("policy")
        }

        ButtonType {
            Layout.fillWidth: true

            text: qsTr("Continue")

            onClicked: root.submit()
        }

        LinkButtonType {
            Layout.alignment: Qt.AlignHCenter

            text: qsTr("Can't sign in?")

            onClicked: root.openSupport()
        }
    }
}
