import QtQuick

// What hovering the bar shows: its actions, and a line of text when something needs attention.
// An upright bar has no room for words, so there each action is only an icon.
Item {
    id: row

    required property Tokens tokens
    required property Dock dock
    required property HistoryModel history
    required property BarController controller
    required property ClipboardMonitor clipboard
    required property string problem

    readonly property string historyIcon: "M13,3c-4.97,0 -9,4.03 -9,9L1,12l3.89,3.89 0.07,0.14L9,12L6,12c0,-3.87 3.13,-7 7,-7s7,3.13 7,7 -3.13,7 -7,7c-1.93,0 -3.68,-0.79 -4.94,-2.06l-1.42,1.42C8.27,19.99 10.51,21 13,21c4.97,0 9,-4.03 9,-9s-4.03,-9 -9,-9zM12,8v5l4.28,2.54 0.72,-1.21 -3.5,-2.08L13.5,8L12,8z"
    readonly property string pauseIcon: "M6,19h4L10,5L6,5v14zM14,5v14h4L18,5h-4z"
    readonly property string resumeIcon: "M8,5v14l11,-7z"
    readonly property string clearIcon: "M6,19c0,1.1 0.9,2 2,2h8c1.1,0 2,-0.9 2,-2L18,7L6,7v12zM19,4h-3.5l-1,-1h-5l-1,1L5,4v2h14L19,4z"
    readonly property string undoIcon: "M12.5,8c-2.65,0 -5.05,0.99 -6.9,2.6L2,7v9h9l-3.62,-3.62c1.39,-1.16 3.16,-1.88 5.12,-1.88 3.54,0 6.55,2.31 7.6,5.5l2.37,-0.78C21.08,11.03 17.15,8 12.5,8z"
    readonly property string settingsIcon: "M3,17v2h6v-2L3,17zM3,5v2h10L13,5L3,5zM13,21v-2h8v-2h-8v-2h-2v6h2zM7,9v2L3,11v2h4v2h2L9,9L7,9zM21,13v-2L11,11v2h10zM15,9h2L17,7h4L21,5h-4L17,3h-2v6z"

    implicitWidth: content.implicitWidth + 2 * tokens.spaceMedium
    implicitHeight: content.implicitHeight + 2 * tokens.spaceMedium

    // Enter, with the arrow keys on one of the buttons.
    function pressActive(): void {
        const button = [historyButton, pauseButton, clearButton, settingsButton][controller.activeButton];
        if (button?.enabled)
            button.click();
    }

    Column {
        id: content
        anchors.centerIn: parent
        spacing: row.tokens.spaceMedium

        Grid {
            anchors.horizontalCenter: parent.horizontalCenter
            columns: row.dock.upright ? 1 : 4
            spacing: row.tokens.spaceMedium

            BarButton {
                id: historyButton
                objectName: "historyButton"
                active: row.controller.activeButton === BarController.HistoryButton
                tokens: row.tokens
                primary: true
                text: qsTr("History")
                symbol: row.historyIcon
                showsText: !row.dock.upright
                onClicked: row.controller.toggleHistory()
            }
            BarButton {
                id: pauseButton
                objectName: "pauseButton"
                active: row.controller.activeButton === BarController.PauseButton
                tokens: row.tokens
                text: row.clipboard.paused ? qsTr("Resume saving") : qsTr("Pause saving")
                symbol: row.dock.upright ? (row.clipboard.paused ? row.resumeIcon : row.pauseIcon) : ""
                onClicked: row.clipboard.paused = !row.clipboard.paused
            }
            BarButton {
                id: clearButton
                objectName: "clearButton"
                active: row.controller.activeButton === BarController.ClearButton
                tokens: row.tokens
                enabled: row.history.canUndoClear || row.history.count > 0
                text: row.history.canUndoClear ? qsTr("Undo clear") : qsTr("Clear history")
                symbol: row.dock.upright ? (row.history.canUndoClear ? row.undoIcon : row.clearIcon) : ""
                onClicked: row.history.canUndoClear ? row.history.undoClear() : row.history.clear()
            }
            BarButton {
                id: settingsButton
                objectName: "settingsButton"
                active: row.controller.activeButton === BarController.SettingsButton
                tokens: row.tokens
                text: qsTr("Settings")
                symbol: row.dock.upright ? row.settingsIcon : ""
                onClicked: row.controller.openSettings()
            }
        }

        Text {
            objectName: "problemText"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: text !== ""
            width: row.dock.upright ? row.tokens.uprightTextWidth : implicitWidth
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: row.problem
            textFormat: Text.PlainText
            color: row.tokens.text
            font.pixelSize: row.tokens.fontMeta
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
    }
}
