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

    focusOnActivation: false

    backAction: function() {
        console.log("[XrayUI][ConfigEditor] back clicked, modified", XraySettingsModel.draftModified)
        if (XraySettingsModel.draftModified) {
            discardDialog.open()
            return
        }
        PageController.closePage()
    }

    Component.onCompleted: console.log("[XrayUI][ConfigEditor] opened, preset", XraySettingsModel.presetId, "valid", XraySettingsModel.draftValid, "length", XraySettingsModel.draftText.length)
    Component.onDestruction: console.log("[XrayUI][ConfigEditor] closed")

    Connections {
        target: XraySettingsModel

        function onDraftChanged() {
            console.log("[XrayUI][ConfigEditor] draft changed, valid", XraySettingsModel.draftValid, "errorLines", XraySettingsModel.draftErrorLines, "status", XraySettingsModel.draftStatus)
            if (editor.text !== XraySettingsModel.draftText) {
                console.log("[XrayUI][ConfigEditor] editor text replaced from model")
                editor.text = XraySettingsModel.draftText
            }
        }
    }

    XrayDiscardDialog {
        id: discardDialog

        onOpened: console.log("[XrayUI][ConfigEditor] discard dialog opened")
        onConfirmed: {
            console.log("[XrayUI][ConfigEditor] discard confirmed")
            PageController.closePage()
        }
    }

    ColumnLayout {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: doneButton.top
        anchors.bottomMargin: 24

        spacing: 0

        NavigationBarType {
            Layout.fillWidth: true

            title: qsTr("Edit config")
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 24

            spacing: 8

            CaptionTextType {
                Layout.fillWidth: true

                text: "server.json"
            }

            ButtonType {
                variant: ButtonType.Surface
                size: ButtonType.Small
                leftImageSource: "qrc:/images/controls/braces.svg"
                text: qsTr("Format")

                onClicked: {
                    const formatted = XraySettingsModel.formatDraft()
                    console.log("[XrayUI][ConfigEditor] format clicked, formatted", formatted)
                    if (!formatted) {
                        PageController.showNotificationMessage(qsTr("Fix the JSON syntax first"))
                    }
                }
            }

            ButtonType {
                variant: ButtonType.Surface
                size: ButtonType.Small
                horizontalPadding: 8
                leftImageSource: "qrc:/images/controls/copy.svg"

                onClicked: {
                    console.log("[XrayUI][ConfigEditor] copy clicked, length", editor.text.length)
                    GC.copyToClipBoard(editor.text)
                    PageController.showNotificationMessage(qsTr("Copied"))
                }
            }
        }

        XrayCodeEditor {
            id: editor

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.maximumHeight: editor.implicitHeight
            Layout.leftMargin: 16
            Layout.rightMargin: 16

            logTag: "ConfigEditor"
            text: XraySettingsModel.draftText
            errorLines: XraySettingsModel.draftErrorLines
            currentLine: errorPanel.currentError?.line ?? 0

            onEdited: function(text) {
                XraySettingsModel.setDraft(text)
            }
        }

        CaptionTextType {
            Layout.fillWidth: true
            Layout.topMargin: 24
            Layout.leftMargin: 16
            Layout.rightMargin: 16

            visible: XraySettingsModel.draftValid
            text: XraySettingsModel.draftStatus
        }

        XrayErrorPanel {
            id: errorPanel

            Layout.fillWidth: true
            Layout.topMargin: 24
            Layout.leftMargin: 16
            Layout.rightMargin: 16

            visible: !XraySettingsModel.draftValid
            errors: XraySettingsModel.draftErrors

            onLineRequested: function(line) {
                console.log("[XrayUI][ConfigEditor] error selected, line", line)
                editor.goToLine(line)
            }

            onFixRequested: function(error) {
                console.log("[XrayUI][ConfigEditor] fix clicked, line", error.line, error.fixLabel)
                editor.replaceText(error.fixOffset, error.fixLength, error.fixText)
            }
        }

        Item {
            Layout.fillHeight: true
        }
    }

    ButtonType {
        id: doneButton

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.bottomMargin: 8 + PageController.safeAreaBottomMargin + GC.keyboardHeight(root.height)

        enabled: XraySettingsModel.draftValid
        text: qsTr("Done")

        onClicked: {
            const committed = XraySettingsModel.commitDraft()
            console.log("[XrayUI][ConfigEditor] done clicked, committed", committed)
            if (committed) {
                PageController.closePage()
            }
        }
    }
}
