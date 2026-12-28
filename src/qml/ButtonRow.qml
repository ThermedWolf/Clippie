import QtQuick

// What hovering the bar shows: its actions, and a line of text when something needs attention.
Item {
    id: row

    required property Tokens tokens
    required property HistoryModel history
    required property BarController controller
    required property ClipboardMonitor clipboard
    required property string problem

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

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: row.tokens.spaceMedium

            BarButton {
                id: historyButton
                objectName: "historyButton"
                active: row.controller.activeButton === BarController.HistoryButton
                tokens: row.tokens
                primary: true
                text: qsTr("History")
                onClicked: row.controller.toggleHistory()
            }
            BarButton {
                id: pauseButton
                objectName: "pauseButton"
                active: row.controller.activeButton === BarController.PauseButton
                tokens: row.tokens
                text: row.clipboard.paused ? qsTr("Resume saving") : qsTr("Pause saving")
                onClicked: row.clipboard.paused = !row.clipboard.paused
            }
            BarButton {
                id: clearButton
                objectName: "clearButton"
                active: row.controller.activeButton === BarController.ClearButton
                tokens: row.tokens
                enabled: row.history.canUndoClear || row.history.count > 0
                text: row.history.canUndoClear ? qsTr("Undo clear") : qsTr("Clear history")
                onClicked: row.history.canUndoClear ? row.history.undoClear() : row.history.clear()
            }
            BarButton {
                id: settingsButton
                objectName: "settingsButton"
                active: row.controller.activeButton === BarController.SettingsButton
                tokens: row.tokens
                text: qsTr("Settings")
                onClicked: row.controller.openSettings()
            }
        }

        Text {
            objectName: "problemText"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: text !== ""
            text: row.problem
            textFormat: Text.PlainText
            color: row.tokens.text
            font.pixelSize: row.tokens.fontMeta
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
    }
}
