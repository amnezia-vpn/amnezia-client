import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Style 1.0

import "./"
import "../Controls2"
import "../Controls2/TextTypes"
import "../Config"
import "../Components"

PageType {
    id: root

    property var validation: ({ valid: false, line: 0, message: "" })

    readonly property bool hasJson: jsonArea.textAreaText.trim() !== ""
    readonly property bool canAdd: root.hasJson && root.validation.valid && nameField.accepted

    function revalidate() {
        root.validation = root.hasJson ? XraySettingsModel.validate(jsonArea.textAreaText)
                                       : { valid: false, line: 0, message: "" }
        console.log("[XrayUI][ImportPreset] validated, length", jsonArea.textAreaText.length, "valid", root.validation.valid, "line", root.validation.line, root.validation.message)
    }

    function scrollToJson() {
        if (jsonArea.textArea.activeFocus) {
            const lowestY = Math.max(0, flickable.contentHeight - flickable.height)
            flickable.contentY = Math.min(jsonArea.y - navigationBar.height, lowestY)
        }
    }

    Component.onCompleted: console.log("[XrayUI][ImportPreset] opened")
    Component.onDestruction: console.log("[XrayUI][ImportPreset] closed")

    FlickableType {
        id: flickable

        anchors.top: parent.top
        anchors.bottom: addButton.top
        anchors.bottomMargin: 24

        contentHeight: content.implicitHeight
        onHeightChanged: root.scrollToJson()

        ColumnLayout {
            id: content

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right

            spacing: 0

            NavigationBarType {
                id: navigationBar

                Layout.fillWidth: true

                title: qsTr("Import preset")
            }

            XrayPresetNameField {
                id: nameField

                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                textField.onEditingFinished: console.log("[XrayUI][ImportPreset] name edited", nameField.textField.text)
            }

            BodyTextType {
                Layout.fillWidth: true
                Layout.topMargin: 24
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.bottomMargin: 12

                text: qsTr("Preset JSON")
            }

            TextAreaType {
                id: jsonArea

                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                placeholderText: "{ \"port\": 443, \"protocol\": \"vless\", … }"
                border.width: 1
                errorText: root.hasJson && !root.validation.valid ? root.validation.message : ""

                textArea.font.family: GC.monospaceFontFamily
                textArea.font.pixelSize: 12
                textArea.font.letterSpacing: 0
                textArea.inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhPreferLatin
                textArea.onTextChanged: root.revalidate()
                textArea.onActiveFocusChanged: root.scrollToJson()
            }

            ListGroupType {
                Layout.fillWidth: true
                Layout.topMargin: 24
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                ListItemType {
                    Layout.fillWidth: true

                    showSeparator: false
                    text: qsTr("Choose .json file")
                    trailingIconSource: "qrc:/images/controls/chevron-right.svg"

                    onClicked: {
                        const filePath = SystemController.getFileName(qsTr("Open XRay preset"), qsTr("JSON files (*.json)"))
                        console.log("[XrayUI][ImportPreset] file chosen", filePath)
                        if (filePath === "") {
                            return
                        }
                        const content = ImportController.readTextFile(filePath)
                        console.log("[XrayUI][ImportPreset] file read, length", content.length)
                        if (content === "") {
                            PageController.showNotificationMessage(qsTr("Could not read the file"))
                            return
                        }
                        jsonArea.textAreaText = content
                        if (nameField.textField.text.trim() === "") {
                            const parts = filePath.split(/[\\/]/)
                            const fileName = parts[parts.length - 1].replace(/\.json$/i, "")
                            nameField.textField.text = XrayPresetsModel.availableName(fileName, nameField.textField.maximumLength)
                        }
                    }
                }
            }
        }
    }

    ButtonType {
        id: addButton

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.bottomMargin: 8 + PageController.safeAreaBottomMargin + GC.keyboardHeight(root.height)

        enabled: root.canAdd
        text: qsTr("Add preset")

        onClicked: {
            const id = XrayPresetsModel.addPreset(nameField.name, jsonArea.textAreaText)
            console.log("[XrayUI][ImportPreset] preset added", id, nameField.name)
            PageController.showNotificationMessage(qsTr("Preset added"))
            PageController.closePage()
        }
    }
}
