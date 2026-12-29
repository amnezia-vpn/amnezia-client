import QtQuick

import "../Controls2"

TextFieldType {
    id: root

    readonly property string email: root.textField.text.trim()

    function validate() {
        if (root.email.length === 0 || root.email.indexOf("@") < 0) {
            PageController.showNotificationMessage(qsTr("Enter a valid email address"))
            return false
        }
        return true
    }

    headerText: qsTr("Email")
    textField.inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
}
