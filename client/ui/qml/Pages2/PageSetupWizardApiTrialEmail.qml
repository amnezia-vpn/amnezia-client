import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import PageEnum 1.0
import Style 1.0

import "./"
import "../Controls2"
import "../Controls2/TextTypes"
import "../Config"
import "../Components"

PageType {
    id: root
    property string trialEmailErrorMessage: ""

    Connections {
        target: SubscriptionUiController

        function onTrialEmailError(message) {
            root.trialEmailErrorMessage = message
            emailField.errorText = message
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

                title: qsTr("Create an account")
                description: qsTr("To manage your subscription")
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                spacing: 24

                EmailTextField {
                    id: emailField

                    Layout.fillWidth: true

                    textField.placeholderText: qsTr("Email")

                    Connections {
                        target: emailField.textField

                        function onTextChanged() {
                            if (root.trialEmailErrorMessage !== "") {
                                root.trialEmailErrorMessage = ""
                                emailField.errorText = ""
                            }
                        }
                    }
                }

                CaptionTextType {
                    Layout.fillWidth: true

                    text: qsTr("We will create an account for your trial subscription and send important subscription updates to this email address")
                }
            }
        }
    }

    BottomBarType {
        id: bottomBar

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        ButtonType {
            id: continueButton

            Layout.fillWidth: true

            text: qsTr("Continue")

            onClicked: {
                root.trialEmailErrorMessage = ""
                emailField.errorText = ""

                if (!emailField.validate()) {
                    return
                }
                PageController.showBusyIndicator(true)
                var ok = SubscriptionUiController.importTrialFromGateway(emailField.email)
                PageController.showBusyIndicator(false)
                if (ok) {
                    PageController.closePage()
                    PageController.closePage()
                }
            }
        }
    }
}
