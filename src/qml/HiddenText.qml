import QtQuick

// Stands for the text of a private copy. Always the same dots, so they tell nothing.
Row {
    id: hidden

    required property Tokens tokens

    spacing: tokens.spaceMedium
    Accessible.ignored: true

    Symbol {
        anchors.verticalCenter: parent.verticalCenter
        width: hidden.tokens.lockSize
        height: hidden.tokens.lockSize
        color: hidden.tokens.textMuted
        // A closed lock.
        path: "M6 10H18A2 2 0 0 1 20 12V20A2 2 0 0 1 18 22H6A2 2 0 0 1 4 20V12A2 2 0 0 1 6 10ZM7 10V7A5 5 0 0 1 17 7V10H15V7A3 3 0 0 0 9 7V10Z"
    }
    Text {
        anchors.verticalCenter: parent.verticalCenter
        textFormat: Text.PlainText
        text: "••••••••"
        color: hidden.tokens.text
        font.pixelSize: hidden.tokens.fontBody
    }
}
