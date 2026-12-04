import QtQuick
import QtQuick.Layouts

import Style 1.0

import "./"
import "../Controls2"
import "../Controls2/TextTypes"

PageType {
    id: root

    readonly property string serverId: ServersUiController.processedServerId
    readonly property string deviceName: DeviceTransferController.scannedDeviceName

    function send() {
        PageController.showBusyIndicator(true)
        DeviceTransferController.send(root.serverId)
    }

    Component.onDestruction: DeviceTransferController.cancelSending()

    Connections {
        target: DeviceTransferController

        function onSent() {
            PageController.showBusyIndicator(false)
            PageController.showNotificationMessage(qsTr("Sent to “%1”").arg(root.deviceName))
            PageController.closePage()
        }

        function onDeviceUnreachable() {
            deliveryFailedDialog.show(deliveryFailedDialog.reasonUnreachable)
        }

        function onDeviceRejected() {
            deliveryFailedDialog.show(deliveryFailedDialog.reasonRejected)
        }

        function onLocalNetworkDenied() {
            deliveryFailedDialog.show(deliveryFailedDialog.reasonLocalNetworkDenied)
        }

        function onSendFailed(errorCode) {
            PageController.showBusyIndicator(false)
            PageController.showErrorMessage(errorCode)
        }
    }

    FlickableType {
        id: flickable

        anchors.top: parent.top
        anchors.bottom: bottomBar.top

        contentHeight: content.implicitHeight

        ColumnLayout {
            id: content

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right

            spacing: 0

            NavigationBarType {
                Layout.fillWidth: true

                title: qsTr("Send to device")
            }

            BodyTextType {
                Layout.fillWidth: true
                Layout.topMargin: 16
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                text: ServersUiController.isServerFromApi(root.serverId)
                      ? qsTr("Once connected, “%1” will take one device slot in your subscription. Slots left: %2")
                        .arg(root.deviceName).arg(ApiAccountInfoModel.data("availableDeviceSlots"))
                      : qsTr("“%1” will get full access to the server “%2”, including server management")
                        .arg(root.deviceName).arg(ServersUiController.serverName(root.serverId))
            }
        }
    }

    BottomBarType {
        id: bottomBar

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        ButtonType {
            Layout.fillWidth: true

            text: qsTr("Send")

            onClicked: root.send()
        }

        ButtonType {
            Layout.fillWidth: true

            variant: ButtonType.Secondary
            text: qsTr("Cancel")

            onClicked: PageController.closePage()
        }
    }

    AlertDialogType {
        id: deliveryFailedDialog

        readonly property string reasonUnreachable: "unreachable"
        readonly property string reasonRejected: "rejected"
        readonly property string reasonLocalNetworkDenied: "localNetworkDenied"

        property string reason: reasonUnreachable

        function show(reason) {
            PageController.showBusyIndicator(false)
            deliveryFailedDialog.reason = reason
            deliveryFailedDialog.open()
        }

        headerText: {
            switch (reason) {
            case reasonRejected: return qsTr("The device rejected the connection")
            case reasonLocalNetworkDenied: return qsTr("No access to the local network")
            default: return qsTr("Couldn't reach the device")
            }
        }
        descriptionText: {
            switch (reason) {
            case reasonRejected:
                return qsTr("Your phone found the device, but the device closed the connection. Its firewall may be blocking %1. Allow incoming connections for %1 on the device and try again")
                       .arg(Qt.application.displayName)
            case reasonLocalNetworkDenied:
                return qsTr("%1 is not allowed to use the local network, so it can't reach the device. Turn on Local Network for %1 in Settings and try again")
                       .arg(Qt.application.displayName)
            default:
                return qsTr("Make sure your phone and the device are on the same network. If your phone is connected to a VPN, disconnect and try again")
            }
        }
        cancelButtonText: qsTr("Close")
        confirmButtonText: reason === reasonLocalNetworkDenied ? qsTr("Open settings") : qsTr("Retry")

        onConfirmed: {
            if (reason === reasonLocalNetworkDenied) {
                DeviceTransferController.openNetworkAccessSettings()
            } else {
                root.send()
            }
        }
    }
}
