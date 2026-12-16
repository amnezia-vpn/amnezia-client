import QtQuick

QuestionDrawer {
    id: root

    function showRejectedHostKey() {
        const rejection = InstallController.sshHostKeyRejection()
        const serverAddress = rejection.hostName + ":" + rejection.port
        const trustHostKey = function() {
            root.close()
            InstallController.trustSshHostKey(rejection.hostName, rejection.port, rejection.seenHostKey)
            PageController.showNotificationMessage(qsTr("Server SSH key confirmed"))
        }
        const cancel = function() {
            root.close()
        }

        if (rejection.pinnedHostKey === "") {
            headerText = qsTr("Trust this server?")
            descriptionText = qsTr("The SSH key of %1 is not trusted yet. Make sure the %2 key fingerprint below matches the one on the server, then trust it and repeat the action.")
                .arg(serverAddress).arg(rejection.seenType)
            copyableValues = [
                { label: qsTr("Fingerprint"), value: rejection.seenFingerprint },
                { label: qsTr("Check on the server"), value: rejection.verifyCommand }
            ]
            yesButtonText = qsTr("Trust")
            yesButtonFunction = trustHostKey
            noButtonText = qsTr("Cancel")
            noButtonFunction = cancel
        } else {
            headerText = qsTr("Server key has changed")
            descriptionText = qsTr("The SSH key of %1 does not match the trusted one. Someone may be intercepting the connection. Trust the new key only if you reinstalled the server, then repeat the action.")
                .arg(serverAddress)
            copyableValues = [
                { label: qsTr("Trusted key"), value: rejection.pinnedHostKey },
                { label: qsTr("New key"), value: rejection.seenHostKey },
                { label: qsTr("Check on the server"), value: rejection.verifyCommand }
            ]
            yesButtonText = qsTr("Cancel")
            yesButtonFunction = cancel
            noButtonText = qsTr("Trust new key")
            noButtonFunction = trustHostKey
        }

        open()
    }

    onAboutToShow: {
        PageController.showBusyIndicator(false)
    }
}
