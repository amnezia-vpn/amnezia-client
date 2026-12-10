import QtQuick

import Style 1.0

import "../Controls2"
import "../Config"

Item {
    id: root

    property alias text: checkBox.text
    property alias descriptionText: checkBox.descriptionText
    property alias checked: checkBox.checked
    property bool showSeparator: false

    signal toggled()

    implicitHeight: checkBox.implicitHeight + 16

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top

        height: 1
        visible: root.showSeparator
        color: AmneziaStyle.color.borderSoft
    }

    CheckBoxType {
        id: checkBox

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 8
        anchors.rightMargin: 16

        spacing: 4
        hoverEnabled: GC.isDesktop()

        onToggled: root.toggled()
    }
}
