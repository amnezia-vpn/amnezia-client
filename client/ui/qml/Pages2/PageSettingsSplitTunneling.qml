import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

import QtCore

import SortFilterProxyModel 0.2

import PageEnum 1.0
import ContainerProps 1.0
import Style 1.0

import "./"
import "../Controls2"
import "../Controls2/TextTypes"
import "../Config"
import "../Components"

PageType {
    id: root

    property var isServerFromTelegramApi: ServersUiController.isServerFromApi(ServersUiController.defaultServerId)
    
    property bool pageEnabled

    Component.onCompleted: {
        if (ConnectionController.isConnected) {
            PageController.showNotificationMessage(qsTr("Cannot change split tunneling settings during active connection"))
            root.pageEnabled = false
        } else if (ServersUiController.isDefaultServerDefaultContainerHasSplitTunneling) {
            PageController.showNotificationMessage(qsTr("Default server does not support split tunneling function"))
            root.pageEnabled = false
        } else {
            root.pageEnabled = true
        }
    }

    Connections {
        target: IpSplitTunnelingController

        function onFinished(message) {
            PageController.showNotificationMessage(message)
        }

        function onErrorOccurred(errorMessage) {
            PageController.showErrorMessage(errorMessage)
        }
    }

    readonly property var routeModes: [
        { type: 1, segmentName: qsTr("Via VPN"), name: qsTr("Only the sites listed here will be accessed through the VPN") },
        { type: 2, segmentName: qsTr("Directly"), name: qsTr("Addresses from the list should not be accessed via VPN") }
    ]

    readonly property int routeModeIndex: IpSplitTunnelingController.routeMode === 2 ? 1 : 0

    /// <summary>Содержит условие поиска с буквальным сопоставлением введённого текста.</summary>
    readonly property string searchPattern: ".*" + addSitePanel.textField.text.replace(/[.*+?^${}()|[\]\\]/g, "\\$&") + ".*"

    ListViewType {
        id: listView

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: addSitePanel.top

        model: SortFilterProxyModel {
            id: proxyIpSplitTunnelingModel
            sourceModel: IpSplitTunnelingModel
            filters: [
                AnyOf {
                    RegExpFilter {
                        roleName: "url"
                        pattern: root.searchPattern
                        caseSensitivity: Qt.CaseInsensitive
                    }
                    RegExpFilter {
                        roleName: "ip"
                        pattern: root.searchPattern
                        caseSensitivity: Qt.CaseInsensitive
                    }
                }
            ]
        }

        header: ColumnLayout {
            width: listView.width

            z: 2

            spacing: 0

            onHeightChanged: {
                if (!listView.moving) {
                    Qt.callLater(listView.positionViewAtBeginning)
                }
            }

            NavigationBarType {
                id: navigationBar

                Layout.fillWidth: true

                title: qsTr("Split tunneling")
            }

            ListItemType {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                enabled: root.pageEnabled

                text: qsTr("Split tunneling")

                onClicked: {
                    splitTunnelingSwitch.toggle()
                    splitTunnelingSwitch.toggled()
                }

                SwitchType {
                    id: splitTunnelingSwitch

                    focusPolicy: Qt.NoFocus

                    checked: IpSplitTunnelingController.isSplitTunnelingEnabled

                    onToggled: IpSplitTunnelingController.toggleSplitTunneling(checked)
                }
            }

            Item {
                id: domainRoutingRow
                objectName: "domainRoutingRow"

                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                visible: Qt.platform.os === "windows"
                implicitHeight: domainRoutingItem.implicitHeight

                ListItemType {
                    id: domainRoutingItem
                    anchors.fill: parent

                    enabled: root.pageEnabled
                    text: qsTr("Dynamic domains and wildcards")
                    Accessible.description: domainRoutingTooltip.text

                    onClicked: {
                        domainRoutingSwitch.toggle()
                        domainRoutingSwitch.toggled()
                    }

                    SwitchType {
                        id: domainRoutingSwitch
                        objectName: "domainRoutingSwitch"
                        focusPolicy: Qt.NoFocus
                        checked: IpSplitTunnelingController.dynamicDomainRoutingEnabled
                        onToggled: IpSplitTunnelingController.dynamicDomainRoutingEnabled = checked
                    }
                }

                HoverHandler {
                    id: domainRoutingHover
                }

                ToolTip {
                    id: domainRoutingTooltip
                    objectName: "domainRoutingTooltip"

                    width: Math.min(320, domainRoutingRow.width)
                    x: (domainRoutingRow.width - width) / 2
                    y: domainRoutingRow.height + 4
                    delay: 500
                    visible: domainRoutingRow.visible && (domainRoutingHover.hovered || domainRoutingItem.visualFocus)

                    text: qsTr("WireGuard / AmneziaWG on Windows. Wildcard rules are ignored when disabled.")
                          + "\n\n"
                          + qsTr("Keeps domains current and matches subdomains with *.example.com. Uses a local TCP/UDP handler; IPv6 destinations and remote ping are not supported. App rules match executable paths, not child processes. Secure DNS settings are not changed; encrypted DNS with hidden hostnames can prevent domain matching.")
                }
            }

            SegmentedControlType {
                id: modeSelector

                Layout.fillWidth: true
                Layout.topMargin: 24
                Layout.leftMargin: 16
                Layout.rightMargin: 16

                enabled: root.pageEnabled

                model: root.routeModes.map(function(mode) { return mode.segmentName })
                currentIndex: root.routeModeIndex

                onActivated: function(index) {
                    if (IpSplitTunnelingController.routeMode !== root.routeModes[index].type) {
                        IpSplitTunnelingController.routeMode = root.routeModes[index].type
                    }
                }

                Connections {
                    target: IpSplitTunnelingController

                    function onRouteModeChanged() {
                        modeSelector.currentIndex = root.routeModeIndex
                    }
                }
            }

            BodyTextType {
                Layout.fillWidth: true
                Layout.topMargin: 8
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.bottomMargin: 24

                text: root.routeModes[modeSelector.currentIndex].name
                color: AmneziaStyle.color.textSecondary
            }
        }

        delegate: Item {
            width: listView.width
            implicitHeight: site.implicitHeight

            enabled: root.pageEnabled

            ListItemType {
                id: site

                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16

                text: url
                subtitle: IpSplitTunnelingController.dynamicDomainRoutingEnabled ? "" : ip
                trailingIconSource: "qrc:/images/controls/trash.svg"

                onClicked: {
                    var headerText = qsTr("Remove ") + url + "?"
                    var yesButtonText = qsTr("Continue")
                    var noButtonText = qsTr("Cancel")

                    var yesButtonFunction = function() {
                        IpSplitTunnelingController.removeSite(proxyIpSplitTunnelingModel.mapToSource(index))
                    }
                    var noButtonFunction = function() {}

                    Dialogs.askQuestion(headerText, "", yesButtonText, noButtonText, yesButtonFunction, noButtonFunction)
                }
            }
        }
    }

    AddSitePanel {
        id: addSitePanel
        objectName: "splitTunnelingAddSitePanel"

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: addSitePanel.textField.activeFocus ? 0 : PageController.imeHeight

        enabled: root.pageEnabled
        placeholderText: qsTr("website or IP")
        moreButtonAccessibleName: qsTr("Additional options")

        onAddClicked: function(text) {
            PageController.showBusyIndicator(true)
            IpSplitTunnelingController.addSite(text)
            PageController.showBusyIndicator(false)
        }

        onMoreClicked: {
            moreActionsMenu.openAbove(addSitePanel.moreButton)
        }
    }

    PopupMenuType {
        id: moreActionsMenu

        PopupMenuItemType {
            id: addImportedSitesButton

            text: qsTr("Add imported sites to existing ones")

            onClicked: {
                moreActionsMenu.close()
                root.selectImportFile(false)
            }
        }

        PopupMenuItemType {
            id: replaceSitesButton

            text: qsTr("Replace site list")

            onClicked: {
                moreActionsMenu.close()
                root.selectImportFile(true)
            }
        }

        PopupMenuItemType {
            id: exportSitesButton

            text: qsTr("Save site list")

            onClicked: {
                moreActionsMenu.close()
                var fileName = ""
                if (GC.isMobile()) {
                    fileName = "amnezia_sites.json"
                } else {
                    fileName = SystemController.getFileName(qsTr("Save sites"),
                                                            qsTr("Sites files (*.json)"),
                                                            StandardPaths.standardLocations(StandardPaths.DocumentsLocation) + "/amnezia_sites",
                                                            true,
                                                            ".json")
                }
                if (fileName !== "") {
                    PageController.showBusyIndicator(true)
                    IpSplitTunnelingController.exportSites(fileName)
                    PageController.showBusyIndicator(false)
                }
            }
        }

        PopupMenuSeparatorType {}

        PopupMenuItemType {
            id: clearSitesButton

            text: qsTr("Clear site list")
            destructive: true

            onClicked: {
                moreActionsMenu.close()
                var headerText = qsTr("Clear site list?")
                var descriptionText = qsTr("All sites will be removed from list.")
                var yesButtonText = qsTr("Continue")
                var noButtonText = qsTr("Cancel")

                var yesButtonFunction = function() {
                    PageController.showBusyIndicator(true)
                    IpSplitTunnelingController.removeSites()
                    PageController.showBusyIndicator(false)
                }
                var noButtonFunction = function() {
                }

                Dialogs.askQuestion(headerText, descriptionText, yesButtonText, noButtonText, yesButtonFunction, noButtonFunction)
            }
        }
    }

    function selectImportFile(replaceExistingSites) {
        var fileName = SystemController.getFileName(qsTr("Open sites file"),
                                                    qsTr("Sites files (*.json)"))
        if (fileName !== "") {
            root.importSites(fileName, replaceExistingSites)
        }
    }

    function importSites(fileName, replaceExistingSites) {
        PageController.showBusyIndicator(true)
        IpSplitTunnelingController.importSites(fileName, replaceExistingSites)
        PageController.showBusyIndicator(false)
    }
}
