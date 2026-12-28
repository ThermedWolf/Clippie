import QtQuick

// Text in the settings: plain, wrapping, in the size and color of a body line.
Text {
    required property Tokens tokens

    textFormat: Text.PlainText
    wrapMode: Text.WordWrap
    color: tokens.text
    font.pixelSize: tokens.fontBody
}
