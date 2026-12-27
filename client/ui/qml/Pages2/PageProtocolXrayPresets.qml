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

    property string menuPresetId
    property string menuPresetName
    property string pendingPresetId

    readonly property int builtinCount: listCount - XrayPresetsModel.customCount
    property int listCount: presetsRepeater.count

    function applyPreset(presetId) {
        if (XraySettingsModel.needsDomain(presetId)) {
            PageController.goToPage(PageEnum.PageProtocolXrayOwnDomain, true, { presetId: presetId })
        } else {
            XraySettingsModel.selectPreset(presetId)
        }
    }

    function choosePreset(presetId) {
        if (!XraySettingsModel.hasJsonEdits) {
            root.applyPreset(presetId)
            return
        }
        root.pendingPresetId = presetId
        discardDialog.open()
    }

    function saveAsPreset() {
        if (XraySettingsModel.serverNameValid && XraySettingsModel.portValid) {
            savePresetSheet.open()
            return
        }
        console.log("[XrayUI][Presets] save as preset blocked, site valid", XraySettingsModel.serverNameValid, "port valid", XraySettingsModel.portValid)
        XraySettingsModel.invalidFieldRequested()
        PageController.closePage()
    }

    Component.onCompleted: console.log("[XrayUI][Presets] opened, presets", presetsRepeater.count, "custom", XrayPresetsModel.customCount, "selected", XraySettingsModel.presetId)
    Component.onDestruction: console.log("[XrayUI][Presets] closed")

    XrayDiscardDialog {
        id: discardDialog

        onConfirmed: root.applyPreset(root.pendingPresetId)
    }

    AlertDialogType {
        id: deleteDialog

        headerText: qsTr("Delete preset?")
        descriptionText: qsTr("“%1” will be removed from the list. Server settings stay as they are").arg(root.menuPresetName)
        confirmButtonText: qsTr("Delete")

        onOpened: console.log("[XrayUI][Presets] delete dialog opened for", root.menuPresetId)
        onConfirmed: {
            console.log("[XrayUI][Presets] delete confirmed", root.menuPresetId, root.menuPresetName)
            XrayPresetsModel.removePreset(root.menuPresetId)
        }
    }

    PopupMenuType {
        id: pageMenu

        PopupMenuItemType {
            text: qsTr("Save as preset")
            iconSource: "qrc:/images/controls/plus.svg"

            onClicked: {
                pageMenu.close()
                root.saveAsPreset()
            }
        }

        PopupMenuSeparatorType {}

        PopupMenuItemType {
            text: qsTr("Share preset")
            iconSource: "qrc:/images/controls/share-2.svg"

            onClicked: {
                pageMenu.close()
                PageController.goToPage(PageEnum.PageProtocolXraySharePreset, true, { presetId: "" })
            }
        }
    }

    PopupMenuType {
        id: presetMenu

        onOpened: console.log("[XrayUI][Presets] menu opened for", root.menuPresetId)

        PopupMenuItemType {
            text: qsTr("Share preset")
            iconSource: "qrc:/images/controls/share-2.svg"

            onClicked: {
                console.log("[XrayUI][Presets] menu share", root.menuPresetId)
                presetMenu.close()
                PageController.goToPage(PageEnum.PageProtocolXraySharePreset, true, { presetId: root.menuPresetId })
            }
        }

        PopupMenuItemType {
            text: qsTr("Rename preset")
            iconSource: "qrc:/images/controls/edit-3.svg"

            onClicked: {
                presetMenu.close()
                renamePresetSheet.open()
            }
        }

        PopupMenuSeparatorType {}

        PopupMenuItemType {
            text: qsTr("Delete preset")
            iconSource: "qrc:/images/controls/trash.svg"
            destructive: true

            onClicked: {
                console.log("[XrayUI][Presets] menu delete", root.menuPresetId)
                presetMenu.close()
                deleteDialog.open()
            }
        }
    }

    XraySavePresetSheet {
        id: savePresetSheet

        parent: root

        headerText: qsTr("Save as preset")

        onSaveRequested: function(name) {
            const id = XraySettingsModel.saveAsPreset(name)
            console.log("[XrayUI][Presets] saved current config as preset", id, name)
            PageController.showNotificationMessage(qsTr("Preset saved"))
        }
    }

    XraySavePresetSheet {
        id: renamePresetSheet

        parent: root

        headerText: qsTr("Rename preset")
        defaultName: root.menuPresetName
        presetId: root.menuPresetId

        onSaveRequested: function(name) {
            XrayPresetsModel.renamePreset(root.menuPresetId, name)
        }
    }

    FlickableType {
        id: flickable

        anchors.fill: parent

        contentHeight: content.implicitHeight + 16 + PageController.safeAreaBottomMargin

        ColumnLayout {
            id: content

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right

            spacing: 0

            NavigationBarType {
                Layout.fillWidth: true

                title: qsTr("Presets")

                IconButtonType {
                    id: pageMenuButton

                    icon.source: "qrc:/images/controls/more-vertical.svg"

                    onClicked: pageMenu.openBelow(pageMenuButton)
                }
            }

            BodyTextType {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.bottomMargin: 12

                text: qsTr("Built-in")
                color: AmneziaStyle.color.textTertiary
            }

            ListGroupType {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                Repeater {
                    id: presetsRepeater

                    model: XrayPresetsModel

                    delegate: RadioItemType {
                        required property int index
                        required property string presetId
                        required property string name
                        required property string description
                        required property bool builtin
                        required property bool recommended
                        required property bool selected

                        Layout.fillWidth: true

                        visible: builtin
                        text: name
                        subtitle: description
                        badgeText: recommended ? qsTr("Recommended") : ""
                        checked: selected
                        showSeparator: index < root.builtinCount - 1

                        onClicked: {
                            console.log("[XrayUI][Presets] built-in preset clicked", presetId, name)
                            root.choosePreset(presetId)
                        }
                    }
                }
            }

            BodyTextType {
                Layout.fillWidth: true
                Layout.topMargin: 24
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.bottomMargin: 12

                visible: XrayPresetsModel.customCount > 0
                text: qsTr("Custom")
                color: AmneziaStyle.color.textTertiary
            }

            ListGroupType {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                visible: XrayPresetsModel.customCount > 0

                Repeater {
                    model: XrayPresetsModel

                    delegate: RadioItemType {
                        id: customItem

                        required property int index
                        required property string presetId
                        required property string name
                        required property string createdAt
                        required property bool builtin
                        required property bool selected

                        Layout.fillWidth: true

                        visible: !builtin
                        text: name
                        subtitle: createdAt
                        checked: selected
                        showSeparator: index < root.listCount - 1

                        onClicked: {
                            console.log("[XrayUI][Presets] custom preset clicked", presetId, name)
                            root.choosePreset(presetId)
                        }

                        IconButtonType {
                            id: menuButton

                            icon.source: "qrc:/images/controls/more-vertical.svg"

                            onClicked: {
                                root.menuPresetId = customItem.presetId
                                root.menuPresetName = customItem.name
                                presetMenu.openBelow(menuButton)
                            }
                        }
                    }
                }
            }

            ListGroupType {
                Layout.fillWidth: true
                Layout.topMargin: 24
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                ListItemType {
                    Layout.fillWidth: true

                    showSeparator: false
                    text: qsTr("Import preset")
                    subtitle: qsTr("From a .json file or pasted text")
                    trailingIconSource: "qrc:/images/controls/chevron-right.svg"

                    onClicked: {
                        console.log("[XrayUI][Presets] import preset clicked")
                        PageController.goToPage(PageEnum.PageProtocolXrayImportPreset)
                    }
                }
            }
        }
    }
}
