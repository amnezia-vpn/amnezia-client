pragma Singleton
import QtQuick

Item {
    readonly property string screenHome: "qrc:/ScreenHome.qml"
    readonly property string screenHomeIntroGifEx1: "qrc:/ScreenHomeIntroGifEx1.qml"

    readonly property int screenWidth: 380
    readonly property int screenHeight: 680

    readonly property int defaultMargin: 20

    readonly property string monospaceFontFamily: Qt.platform.os === "ios" || Qt.platform.os === "osx" ? "Menlo" : "monospace"

    function isMobile() {
        if (Qt.platform.os === "android" ||
                Qt.platform.os === "ios") {
            return true
        }
        return false
    }

    function isDesktop() {
        if (Qt.platform.os === "windows" ||
                Qt.platform.os === "linux" ||
                Qt.platform.os === "osx") {
            return true
        }
        return false
    }

    function keyboardHeight(windowHeight) {
        if (PageController.imeHeight > 0) {
            return PageController.imeHeight
        }
        if (Qt.platform.os === "ios" && Qt.inputMethod.visible) {
            const keyboard = Qt.inputMethod.keyboardRectangle
            return keyboard.height > 0 ? Math.max(0, Math.round(windowHeight - keyboard.y)) : 0
        }
        return 0
    }

    TextEdit{
        id: clipboard
        visible: false
    }

    function copyToClipBoard(text) {
        clipboard.text = text
        clipboard.selectAll()
        clipboard.copy()
        clipboard.select(0, 0)
    }
}
