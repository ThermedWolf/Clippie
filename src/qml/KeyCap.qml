import QtQuick

// A key on the keyboard, or something else to do while holding the shortcut keys.
Rectangle {
    id: cap

    required property Tokens tokens
    property alias text: label.text

    implicitWidth: Math.max(implicitHeight, label.implicitWidth + 2 * tokens.spaceMedium)
    implicitHeight: tokens.keyCapSize
    radius: tokens.spaceMedium
    color: tokens.cardHover
    border.width: 1
    border.color: tokens.border

    Text {
        id: label
        anchors.centerIn: parent
        textFormat: Text.PlainText
        color: cap.tokens.text
        font.pixelSize: cap.tokens.fontKey
        font.weight: Font.DemiBold
    }
}
