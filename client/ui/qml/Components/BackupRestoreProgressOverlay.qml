import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Style 1.0

import "../Controls2"
import "../Controls2/TextTypes"

Popup {
    id: root

    property Item blurSource
    property int percent: 0
    property string stepText

    function start() {
        root.percent = 0
        root.stepText = ""
        PageController.disableControls(true)
        root.open()
    }

    function finish() {
        root.close()
        PageController.disableControls(false)
    }

    parent: Overlay.overlay
    anchors.centerIn: parent

    width: Math.min(parent.width - 32, 360)

    modal: true
    closePolicy: Popup.NoAutoClose

    padding: 24

    Overlay.modal: Rectangle {
        color: AmneziaStyle.color.bgOverlay
    }

    background: BackdropBlurType {
        sourceItem: root.blurSource
        blurRadius: 20
        radius: 16
        tintColor: Qt.alpha(AmneziaStyle.color.bgOverlay, 0.75)
        borderColor: AmneziaStyle.color.transparent
    }

    contentItem: ColumnLayout {
        spacing: 0

        H2TextType {
            Layout.fillWidth: true

            horizontalAlignment: Text.AlignHCenter

            text: qsTr("%1%").arg(root.percent)
        }

        ProgressBarType {
            Layout.fillWidth: true
            Layout.topMargin: 16

            from: 0
            to: 100
            value: root.percent
        }

        SmallTextType {
            Layout.fillWidth: true
            Layout.topMargin: 12

            horizontalAlignment: Text.AlignHCenter

            text: root.stepText
        }
    }

    Connections {
        target: BackupController
        enabled: root.visible

        function onProgressChanged(percent, message) {
            root.percent = percent
            root.stepText = message
        }
    }
}
