import QtQuick
import QtQuick.Layouts

import Style 1.0

import "../Controls2"
import "../Controls2/TextTypes"

Rectangle {
    id: root

    property var errors: []
    property int currentIndex: 0

    readonly property var currentError: root.errors[Math.min(root.currentIndex, root.errors.length - 1)] ?? null

    signal lineRequested(int line)
    signal fixRequested(var error)

    function moveBy(step) {
        root.currentIndex = (root.currentIndex + step + root.errors.length) % root.errors.length
        root.lineRequested(root.currentError.line)
    }

    onErrorsChanged: root.currentIndex = Math.max(0, Math.min(root.currentIndex, root.errors.length - 1))

    implicitHeight: content.implicitHeight + 24

    radius: 16
    color: AmneziaStyle.color.bgSurface

    ColumnLayout {
        id: content

        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 12
        anchors.bottomMargin: 12

        spacing: 4

        CaptionTextType {
            Layout.fillWidth: true

            text: qsTr("Error %1 of %2").arg(root.currentIndex + 1).arg(root.errors.length)
            color: AmneziaStyle.color.textSecondary
        }

        CaptionTextType {
            Layout.fillWidth: true

            text: root.currentError?.message ?? ""
            color: AmneziaStyle.color.statusDestructive
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 8

            spacing: 8

            ButtonType {
                visible: text !== ""
                focusPolicy: Qt.TabFocus

                variant: ButtonType.Secondary
                size: ButtonType.Small
                text: root.currentError?.fixLabel ?? ""

                onClicked: {
                    root.fixRequested(root.currentError)
                    if (root.currentError) {
                        root.lineRequested(root.currentError.line)
                    }
                }
            }

            Item {
                Layout.fillWidth: true
            }

            Rectangle {
                implicitWidth: arrows.implicitWidth - 16
                implicitHeight: arrows.implicitHeight - 12

                radius: 12
                color: AmneziaStyle.color.bgSurfaceAlt

                Row {
                    id: arrows

                    anchors.centerIn: parent

                    IconButtonType {
                        implicitWidth: 48
                        implicitHeight: 48
                        verticalPadding: 6
                        leftPadding: 8
                        rightPadding: 4
                        topInset: 6
                        bottomInset: 6
                        leftInset: 8
                        rightInset: 4

                        focusPolicy: Qt.TabFocus
                        Accessible.name: qsTr("Previous error")

                        size: IconButtonType.Small
                        icon.source: "qrc:/images/controls/chevron-up.svg"

                        onClicked: root.moveBy(-1)
                    }

                    IconButtonType {
                        implicitWidth: 48
                        implicitHeight: 48
                        verticalPadding: 6
                        leftPadding: 4
                        rightPadding: 8
                        topInset: 6
                        bottomInset: 6
                        leftInset: 4
                        rightInset: 8

                        focusPolicy: Qt.TabFocus
                        Accessible.name: qsTr("Next error")

                        size: IconButtonType.Small
                        icon.source: "qrc:/images/controls/chevron-down.svg"

                        onClicked: root.moveBy(1)
                    }
                }
            }
        }
    }
}
