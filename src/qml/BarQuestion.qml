import QtQuick

// A question in the bar, with one button to agree and one to refuse.
Item {
    id: question

    required property Tokens tokens
    required property string title
    required property string detail
    required property string acceptText
    required property string declineText

    // The answer was yes, and is being carried out.
    property bool busy: false
    // It can appear right under a click meant for something else.
    property bool ready: false

    signal accepted
    signal declined

    implicitWidth: content.implicitWidth + 2 * tokens.spaceExtraLarge
    implicitHeight: content.implicitHeight + 2 * tokens.spaceExtraLarge

    onVisibleChanged: ready = false

    Timer {
        // A binding, since a question can be there from the start and then never becomes visible.
        running: question.visible
        interval: question.tokens.durationQuestionDelay
        onTriggered: question.ready = true
    }

    Column {
        id: content
        anchors.centerIn: parent
        spacing: question.tokens.spaceMedium

        SettingsText {
            objectName: "questionTitle"
            tokens: question.tokens
            anchors.horizontalCenter: parent.horizontalCenter
            text: question.title
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        SettingsText {
            objectName: "questionDetail"
            tokens: question.tokens
            anchors.horizontalCenter: parent.horizontalCenter
            text: question.detail
            color: question.tokens.textMuted
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: question.tokens.spaceMedium

            BarButton {
                objectName: "acceptButton"
                tokens: question.tokens
                primary: true
                enabled: question.ready && !question.busy
                text: question.acceptText
                onClicked: question.accepted()
            }
            BarButton {
                objectName: "declineButton"
                tokens: question.tokens
                text: question.declineText
                onClicked: question.declined()
            }
        }
    }
}
