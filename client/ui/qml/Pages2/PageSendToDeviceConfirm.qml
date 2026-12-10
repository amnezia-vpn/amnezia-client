import QtQuick
import QtQuick.Layouts

import Style 1.0

import "./"
import "../Controls2"
import "../Controls2/TextTypes"
import "../Components"

PageType {
    id: root

    readonly property var serverIds: DeviceTransferController.offeredServerIds
    readonly property string deviceName: DeviceTransferController.scannedDeviceName
    readonly property bool isSelectionNeeded: serverIds.length > 1

    property var selectedServerIds: isSelectionNeeded ? [] : serverIds
    property var availableSlots: ({})

    function send() {
        PageController.showBusyIndicator(true)
        DeviceTransferController.send(root.selectedServerIds)
    }

    function setServerSelected(serverId, isSelected) {
        const otherIds = root.selectedServerIds.filter(id => id !== serverId)
        root.selectedServerIds = isSelected ? root.serverIds.filter(id => id === serverId || otherIds.includes(id)) : otherIds
    }

    function loadAvailableSlots() {
        const slots = {}
        for (const serverId of root.serverIds) {
            if (!ServersUiController.isServerFromApi(serverId)) {
                continue
            }
            if (!SubscriptionUiController.getAccountInfo(serverId, false)) {
                return false
            }
            slots[serverId] = ApiAccountInfoModel.data("availableDeviceSlots")
        }
        root.availableSlots = slots
        return true
    }

    Component.onCompleted: {
        PageController.showBusyIndicator(true)
        const isLoaded = root.loadAvailableSlots()
        PageController.showBusyIndicator(false)
        if (!isLoaded) {
            Qt.callLater(() => PageController.closePage())
        }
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

        function onCodeExpired() {
            PageController.showBusyIndicator(false)
            PageController.showNotificationMessage(qsTr("The code has expired. Reopen the receiving screen on the device and scan the new code"))
            PageController.closePage()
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

                text: {
                    if (root.isSelectionNeeded) {
                        return qsTr("Choose what to send to “%1”").arg(root.deviceName)
                    }
                    const serverId = root.serverIds[0]
                    return ServersUiController.isServerFromApi(serverId)
                           ? qsTr("Once connected, “%1” will take one device slot in your subscription. Slots left: %2")
                             .arg(root.deviceName).arg(root.availableSlots[serverId])
                           : qsTr("“%1” will get full access to the server “%2”, including server management")
                             .arg(root.deviceName).arg(ServersUiController.serverName(serverId))
                }
            }

            ListGroupType {
                Layout.fillWidth: true
                Layout.topMargin: 16
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                visible: root.isSelectionNeeded

                Repeater {
                    model: root.isSelectionNeeded ? root.serverIds : []

                    delegate: SendToDeviceServerCheckBox {
                        required property string modelData
                        required property int index

                        Layout.fillWidth: true

                        showSeparator: index > 0
                        checked: root.selectedServerIds.includes(modelData)
                        text: ServersUiController.serverName(modelData)
                        descriptionText: ServersUiController.isServerFromApi(modelData)
                                         ? qsTr("Will take one slot. Slots left: %1").arg(root.availableSlots[modelData])
                                         : qsTr("Full access, including server management")

                        onToggled: root.setServerSelected(modelData, checked)
                    }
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
            Layout.fillWidth: true

            enabled: root.selectedServerIds.length > 0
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
                return qsTr("Make sure your phone and the device are on the same network and it is not a guest network. Turn off VPN on both devices if it is on. On a computer, allow %1 in the firewall and try again")
                       .arg(Qt.application.displayName)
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
