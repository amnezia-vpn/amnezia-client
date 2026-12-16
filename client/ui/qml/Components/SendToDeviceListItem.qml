import QtQuick

import "../Controls2"

ListItemType {
    id: root

    property var serverIds: []

    text: qsTr("Send to device")
    subtitle: qsTr("Via QR code on the device screen")
    trailingIconSource: "qrc:/images/controls/chevron-right.svg"

    onClicked: DeviceTransferController.startScanning(root.serverIds,
                                                      qsTr("Send to device"),
                                                      qsTr("Point the camera at the QR code on the device screen. Your phone and the device must be on the same network"))
}
