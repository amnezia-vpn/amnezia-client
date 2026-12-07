import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import PageEnum 1.0
import Style 1.0

import "./"
import "../Controls2"
import "../Controls2/TextTypes"
import "../Config"

PageType {
    id: root

    property string backupFilePath: ""
    property string backupFileName: ""
    property string serverName: ""
    property string serverIp: ""
    property bool isFromSetupWizard: false

    property bool restoreReplaceMode: false

    FlickableType {
        id: flickable

        anchors.top: parent.top
        anchors.bottom: parent.bottom

        contentHeight: content.implicitHeight + 16

        ColumnLayout {
            id: content

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right

            spacing: 0

            NavigationBarType {
                Layout.fillWidth: true

                title: qsTr("Restore from backup")
                description: (serverIp && serverIp.length > 0) ? qsTr("%1 on %2").arg(backupFileName).arg(serverIp) : backupFileName
            }

            ListItemType {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                text: qsTr("Add data from backup")
                subtitle: qsTr("Protocols and services from the backup that are not on the server will be installed. Already installed ones will not change")
                maximumLineCount: 3
                trailingIconSource: "qrc:/images/controls/chevron-right.svg"

                onClicked: startRestore(false)
            }

            ListItemType {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                text: qsTr("Replace")
                subtitle: qsTr("All protocols and services on the server will be replaced with the backup contents. Issued access will stop working")
                maximumLineCount: 3
                destructive: true
                trailingIconSource: "qrc:/images/controls/chevron-right.svg"
                showSeparator: false

                onClicked: startRestore(true)
            }
        }
    }

    function startRestore(replaceMode) {
        restoreReplaceMode = replaceMode
        PageController.showBusyIndicator(true)

        BackupController.startRestore(backupFilePath, replaceMode)
    }

    Connections {
        target: BackupController

        function onRestoreFinished(result) {
            PageController.showBusyIndicator(false)
            navigateToRestoredPage(result)
        }

        function onProgressChanged(percent, message) {
            PageController.showNotificationMessage(message)
        }

        function onErrorOccurred(errorMessage) {
            PageController.showBusyIndicator(false)
            PageController.showErrorMessage(qsTr("Backup restore error: %1").arg(errorMessage))
        }
    }

    function navigateToRestoredPage(result) {
        var actualServerName = serverName
        if (root.isFromSetupWizard && ServersUiController.getServersCount() > 0) {
            var lastServerId = ServersUiController.getServerId(ServersUiController.getServersCount() - 1)
            actualServerName = ServersUiController.serverName(lastServerId) || qsTr("Server")
        } else if (!serverName || serverName.length === 0) {
            actualServerName = ServersUiController.serverName(ServersUiController.processedServerId) || qsTr("Server")
        }

        var parentItem = root.parent

        if (root.isFromSetupWizard) {
            while (parentItem && typeof parentItem.push !== "function") {
                parentItem = parentItem.parent
            }
            if (parentItem && typeof parentItem.push === "function") {
                parentItem.push(PageController.getPagePath(PageEnum.PageSettingsServerBackupRestored), {
                    "backupFileName": backupFileName,
                    "serverName": actualServerName,
                    "serverIp": serverIp,
                    "isFromSetupWizard": true,
                    "restoreResult": result
                })
            }
        } else {
            while (parentItem && parentItem.objectName !== "tabBarStackView") {
                parentItem = parentItem.parent
            }
            if (parentItem && typeof parentItem.push === "function") {
                parentItem.push(PageController.getPagePath(PageEnum.PageSettingsServerBackupRestored), {
                    "backupFileName": backupFileName,
                    "serverName": actualServerName,
                    "serverIp": serverIp,
                    "isFromSetupWizard": false,
                    "restoreResult": result
                })
            } else {
                console.warn("Could not find StackView to navigate to restored page")
            }
        }
    }
}
