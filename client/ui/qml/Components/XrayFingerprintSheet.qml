import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Style 1.0

import "../Controls2"
import "../Controls2/TextTypes"

SheetType {
    id: root

    readonly property string defaultFingerprint: "firefox"

    expandedHeight: content.implicitHeight + 16 + 16 + PageController.safeAreaBottomMargin

    ColumnLayout {
        id: content

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.topMargin: 16
        anchors.leftMargin: 16
        anchors.rightMargin: 16

        spacing: 0

        H2TextType {
            Layout.fillWidth: true
            Layout.bottomMargin: 24

            text: qsTr("Browser fingerprint")
        }

        SmallTextType {
            Layout.fillWidth: true
            Layout.bottomMargin: 12

            visible: !XraySettingsModel.usesOwnDomain
            text: qsTr("For REALITY")
        }

        Repeater {
            id: fingerprints

            model: [root.defaultFingerprint, "chrome", "safari"]

            delegate: RadioItemType {
                required property int index
                required property string modelData

                Layout.fillWidth: true

                text: modelData
                subtitle: modelData === root.defaultFingerprint ? qsTr("Default") : ""
                checked: XraySettingsModel.fingerprint === modelData
                showSeparator: index < fingerprints.count - 1

                onClicked: {
                    XraySettingsModel.fingerprint = modelData
                    root.close()
                }
            }
        }
    }
}
