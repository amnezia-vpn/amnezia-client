import QtQuick
import QtQuick.Layouts

import Style 1.0

import "../Controls2/TextTypes"

CaptionTextType {
    id: root

    readonly property bool isAppStoreBuild: Qt.platform.os === "ios" || IsMacOsNeBuild
    readonly property string termsUrl: root.isAppStoreBuild ? "https://www.apple.com/legal/internet-services/itunes/dev/stdeula/"
                                                            : String(ApiServicesModel.getSelectedServiceData("termsOfUseUrl"))
    readonly property string privacyUrl: root.isAppStoreBuild ? LanguageUiController.getCurrentSiteUrl("policy")
                                                              : String(ApiServicesModel.getSelectedServiceData("privacyPolicyUrl"))

    Layout.fillWidth: true

    horizontalAlignment: Text.AlignHCenter
    textFormat: Text.RichText
    color: AmneziaStyle.color.textAccent

    text: qsTr("By continuing, you agree to the <a href=\"%1\" style=\"color: %3;\">Terms of Use</a> and <a href=\"%2\" style=\"color: %3;\">Privacy Policy</a>")
            .arg(root.termsUrl)
            .arg(root.privacyUrl)
            .arg(AmneziaStyle.color.textAccent)

    onLinkActivated: function(link) {
        Qt.openUrlExternally(link)
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor
    }
}
