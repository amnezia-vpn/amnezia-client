import QtQuick
import QtQuick.Layouts

import Style 1.0

import "./"
import "../Controls2"
import "../Controls2/TextTypes"
import "../Components"

PageType {
    id: root

    property bool isPackageReceived: false

    function restartAfterFailedImport() {
        if (root.isPackageReceived) {
            root.isPackageReceived = false
            DeviceTransferController.startReceiving()
        }
    }

    Component.onCompleted: DeviceTransferController.startReceiving()
    Component.onDestruction: DeviceTransferController.stopReceiving()

    Connections {
        target: DeviceTransferController

        function onPackageReceived() {
            root.isPackageReceived = true
        }

        function onAlreadyOnDevice() {
            PageController.showNotificationMessage(qsTr("Already on this device"))
            PageController.goToPageHome()
        }

        function onErrorOccurred(errorCode) {
            PageController.showErrorMessage(errorCode)
            root.restartAfterFailedImport()
        }
    }

    Connections {
        target: ImportController

        function onImportFinished() {
            PageController.goToPageHome()
        }

        function onImportErrorOccurred(error, goToPageHome) {
            root.restartAfterFailedImport()
        }
    }

    FlickableType {
        id: flickable

        anchors.fill: parent

        contentHeight: content.implicitHeight + 24 + PageController.safeAreaBottomMargin

        ColumnLayout {
            id: content

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right

            spacing: 0

            NavigationBarType {
                Layout.fillWidth: true

                title: qsTr("Receive from phone")
            }

            QrCodeCard {
                Layout.fillWidth: true
                Layout.maximumWidth: 360
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 16
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                visible: DeviceTransferController.receiveQrCode !== ""

                source: DeviceTransferController.receiveQrCode
            }

            BodyTextType {
                Layout.fillWidth: true
                Layout.topMargin: 24
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                text: qsTr("1. Connect your phone to the same network as this device\n2. On your phone, open the server settings and tap “Send to device”\n3. Point your phone's camera at the QR code")
            }
        }
    }
}
