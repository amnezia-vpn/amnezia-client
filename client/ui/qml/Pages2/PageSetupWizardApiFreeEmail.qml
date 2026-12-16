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

    function submit() {
        if (!emailField.validate()) {
            return
        }
        PageController.showBusyIndicator(true)
        Qt.callLater(function() {
            SubscriptionUiController.requestFreeEmailCode(emailField.email)
            PageController.showBusyIndicator(false)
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

            EmailTextField {
                id: emailField

                Layout.fillWidth: true
                Layout.topMargin: 16
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                textField.placeholderText: qsTr("Enter your email")

                textField.onAccepted: root.submit()
            }
        }
    }

    BottomBarType {
        id: bottomBar

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        TermsAndPrivacyText {}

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
