import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SortFilterProxyModel 0.2

import PageEnum 1.0
import ContainerProps 1.0
import ProtocolProps 1.0
import Style 1.0

import "./"
import "../Controls2"
import "../Config"

PageType {
    id: root

    property bool isEasySetup: true

    property int dockerContainer
    property int containerDefaultPort
    property int containerDefaultTransportProto

    property bool isRestoreFromBackup: false
    property string backupFilePath: ""
    property bool waitingForServerToAdd: false

    Connections {
        target: InstallController

        function onInstallServerFinished(finishedMessage) {
            if (root.waitingForServerToAdd) {
                root.waitingForServerToAdd = false
                ServersUiController.setProcessedServerId(ServersUiController.getServerId(ServersUiController.getServersCount() - 1))
                PageController.showBusyIndicator(true)
                BackupController.startRestore(root.backupFilePath, false)
            }
        }
    }

    Connections {
        target: BackupController
        enabled: root.isRestoreFromBackup

        function onRestoreFinished(result) {
            root.isRestoreFromBackup = false
            PageController.showBusyIndicator(false)

            var fileInfo = BackupController.getBackupFileInfo(root.backupFilePath)
            var serverId = ServersUiController.processedServerId

            var stackView = root.parent
            while (stackView && typeof stackView.push !== "function") {
                stackView = stackView.parent
            }
            if (stackView) {
                stackView.push(PageController.getPagePath(PageEnum.PageSettingsServerBackupRestored), {
                    "backupFileName": fileInfo.fileName,
                    "serverName": ServersUiController.serverName(serverId) || qsTr("Server"),
                    "serverIp": ServersUiController.serverHostName(serverId) || "",
                    "isFromSetupWizard": true,
                    "restoreResult": result
                })
            }
        }

        function onProgressChanged(percent, message) {
            PageController.showNotificationMessage(message)
        }

        function onErrorOccurred(errorMessage) {
            root.isRestoreFromBackup = false
            BackupController.removeProcessedServerWithoutContainers()
            PageController.showBusyIndicator(false)
            PageController.showErrorMessage(qsTr("Backup restore error: %1").arg(errorMessage))
        }
    }

    SortFilterProxyModel {
        id: proxyContainersModel

        sourceModel: ContainersModel
        filters: [
            ValueFilter {
                roleName: "isEasySetupContainer"
                value: true
            }
        ]
        sorters: RoleSorter {
            roleName: "easySetupOrder"
            sortOrder: Qt.DescendingOrder
        }
    }

    function selectContainer(container) {
        root.isEasySetup = true
        root.dockerContainer = container

        var defaultContainerProto = ContainerProps.defaultProtocol(container)
        root.containerDefaultPort = InstallController.getPortForInstall(defaultContainerProto)
        root.containerDefaultTransportProto = InstallController.defaultTransportProto(defaultContainerProto)
    }

    FlickableType {
        id: flickable

        anchors.top: parent.top
        anchors.bottom: bottomBar.top

        contentHeight: content.implicitHeight + 16

        ColumnLayout {
            id: content

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right

            spacing: 0

            NavigationBarType {
                Layout.fillWidth: true

                title: qsTr("Choose Installation Type")
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                spacing: 12

                Repeater {
                    model: proxyContainersModel

                    delegate: SelectableListItemType {
                        required property int index
                        required property int dockerContainer
                        required property string easySetupHeader
                        required property string easySetupDescription

                        Layout.fillWidth: true

                        showSeparator: index > 0

                        text: easySetupHeader
                        subtitle: easySetupDescription

                        checked: root.isEasySetup && root.dockerContainer === dockerContainer

                        onClicked: root.selectContainer(dockerContainer)

                        Component.onCompleted: {
                            if (index === 0) {
                                root.selectContainer(dockerContainer)
                            }
                        }
                    }
                }

                SelectableListItemType {
                    Layout.fillWidth: true

                    text: qsTr("Manual")
                    subtitle: qsTr("Choose a VPN protocol")

                    checked: !root.isEasySetup

                    onClicked: root.isEasySetup = false
                }

                SelectableListItemType {
                    Layout.fillWidth: true

                    text: qsTr("Restore from backup")
                    subtitle: qsTr("Restoration of VPN protocols, services, all server settings and users")

                    ButtonGroup.group: buttonGroup

                    onClicked: {
                        var filter = GC.isMobile() ? "*.gz *.tgz *.tar.gz" : "Backup files (*.tar.gz *.backup *.tgz *.gz)"
                        var localPath = SystemController.getFileName(qsTr("Select Backup to Restore"), filter, "", false, "")

                        if (!localPath || localPath.length === 0) {
                            return
                        }

                        root.backupFilePath = localPath
                        root.isRestoreFromBackup = true

                        root.waitingForServerToAdd = true
                        InstallController.addEmptyServer()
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

        filled: true

        ButtonType {
            id: continueButton

            Layout.fillWidth: true

            text: qsTr("Continue")

            onClicked: {
                if (root.isEasySetup) {
                    ServersUiController.processedContainerIndex = root.dockerContainer
                    PageController.goToPage(PageEnum.PageSetupWizardInstalling)
                    InstallController.install(root.dockerContainer,
                                              root.containerDefaultPort,
                                              root.containerDefaultTransportProto,
                                              ServersUiController.processedServerId)
                } else {
                    PageController.goToPage(PageEnum.PageSetupWizardProtocols)
                }
            }
        }

        ButtonType {
            id: setupLaterButton

            Layout.fillWidth: true

            variant: ButtonType.Secondary

            visible: {
                if (PageController.isTriggeredByConnectButton()) {
                    PageController.setTriggeredByConnectButton(false)
                    return false
                }

                return true
            }

            text: qsTr("Skip setup")

            onClicked: {
                PageController.goToPage(PageEnum.PageSetupWizardInstalling)
                InstallController.addEmptyServer()
            }
        }
    }
}
