import QtQuick
import QtQuick.Templates as T

// A short text field. The label beside it names it, so it needs its own accessible name.
T.TextField {
    id: field

    required property Tokens tokens
    property bool invalid: false

    implicitWidth: 112
    implicitHeight: tokens.settingHeight
    leftPadding: tokens.spaceLarge
    rightPadding: tokens.spaceLarge
    verticalAlignment: TextInput.AlignVCenter
    color: tokens.text
    placeholderTextColor: tokens.textMuted
    selectionColor: tokens.accent
    selectedTextColor: tokens.accentText
    font.pixelSize: tokens.fontBody
    selectByMouse: true

    background: Rectangle {
        radius: field.tokens.radiusCard
        color: field.tokens.card
        border.width: field.activeFocus || field.invalid ? field.tokens.focusRing : 1
        border.color: field.activeFocus ? field.tokens.accent : field.tokens.textMuted
    }
}
