import QtQuick

import "../Controls2"

TextFieldType {
    id: root

    property string presetId

    readonly property string name: textField.text.trim()
    readonly property bool accepted: root.name !== "" && !root.hasError

    function validate() {
        root.errorText = XrayPresetsModel.isNameTaken(textField.text, root.presetId)
                         ? qsTr("This name already exists. Enter another one") : ""
    }

    headerText: qsTr("Name")
    textField.maximumLength: 60
    textField.onTextChanged: root.validate()
}
