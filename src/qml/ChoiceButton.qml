import QtQuick
import QtQuick.Templates as T

// A pill that is on or off: one choice of a few, or a key that is part of the shortcut.
T.AbstractButton {
    id: choice

    required property Tokens tokens
    property bool chosen: false
    property bool exclusive: true

    implicitWidth: label.implicitWidth + 2 * tokens.spaceExtraLarge
    implicitHeight: tokens.buttonHeight
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.5
    Accessible.role: exclusive ? Accessible.RadioButton : Accessible.CheckBox
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: chosen

    background: Rectangle {
        radius: choice.tokens.radiusButton
        color: {
            if (choice.chosen)
                return choice.tokens.accent;
            return choice.hovered ? choice.tokens.cardHover : choice.tokens.card;
        }
        border.width: choice.visualFocus ? choice.tokens.focusRing : 1
        border.color: choice.visualFocus ? choice.tokens.text : choice.tokens.border
    }

    contentItem: Text {
        id: label
        text: choice.text
        textFormat: Text.PlainText
        color: choice.chosen ? choice.tokens.accentText : choice.tokens.text
        font.pixelSize: choice.tokens.fontBody
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }
}
