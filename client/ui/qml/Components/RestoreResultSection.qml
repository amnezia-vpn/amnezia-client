import QtQuick
import QtQuick.Layouts

import "../Controls2"
import "../Controls2/TextTypes"

ColumnLayout {
    id: root

    property string title
    property var names: []

    visible: root.names.length > 0

    spacing: 4

    SectionHeaderType {
        Layout.fillWidth: true

        level: SectionHeaderType.Section
        headerText: root.title
    }

    Repeater {
        model: root.names

        BodyTextType {
            Layout.fillWidth: true

            text: modelData
        }
    }
}
