import QtQuick

import PageEnum 1.0

import "../Controls2"

ListItemType {
    id: root

    property bool isScanning: false

    text: qsTr("Send to device")
    subtitle: qsTr("Via QR code on the device screen")
    trailingIconSource: "qrc:/images/controls/chevron-right.svg"

    onClicked: {
        root.isScanning = true
        DeviceTransferController.startScanning(qsTr("Send to device"),
                                               qsTr("Point the camera at the QR code on the device screen. Your phone and the device must be on the same network"))
    }

    Connections {
        target: DeviceTransferController
        enabled: root.isScanning

        function onCodeScanned() {
            root.isScanning = false
            PageController.goToPage(PageEnum.PageSendToDeviceConfirm)
        }

        function onCameraAccessDenied() {
            root.isScanning = false
            PageController.showNotificationMessage(qsTr("Allow camera access for %1 in Settings to scan the code").arg(Qt.application.displayName))
        }
    }
}
