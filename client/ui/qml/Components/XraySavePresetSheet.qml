import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Style 1.0

import "../Controls2"
import "../Controls2/TextTypes"
import "../Config"

SheetType {
    id: root

    property string headerText
    property string defaultName
    property alias presetId: nameField.presetId

    signal saveRequested(string name)

    expandedHeight: content.implicitHeight + 16 + 8 + PageController.safeAreaBottomMargin + PageController.imeHeight

    onAboutToShow: {
        console.log("[XrayUI][SavePresetSheet] opened, default name", root.defaultName)
        nameField.textField.text = root.defaultName
        nameField.validate()
    }
    onClosed: console.log("[XrayUI][SavePresetSheet] closed")

    ColumnLayout {
        id: content

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.topMargin: 16
        anchors.leftMargin: 16
        anchors.rightMargin: 16

        spacing: 12

        H2TextType {
            Layout.fillWidth: true
            Layout.bottomMargin: 12

            text: root.headerText
        }

        XrayPresetNameField {
            id: nameField

            Layout.fillWidth: true
        }

        ButtonType {
            Layout.fillWidth: true

            enabled: nameField.accepted
            text: qsTr("Save")

            onClicked: {
                console.log("[XrayUI][SavePresetSheet] save clicked, name", nameField.name)
                root.saveRequested(nameField.name)
                root.close()
            }
        }
    }
}
