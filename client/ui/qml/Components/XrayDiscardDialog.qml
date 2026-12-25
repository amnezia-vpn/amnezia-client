import QtQuick

import "../Controls2"

AlertDialogType {
    headerText: qsTr("Discard changes?")
    descriptionText: qsTr("Your edits to the config will be lost")
    confirmButtonText: qsTr("Discard")
}
