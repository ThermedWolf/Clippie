import QtQuick
import QtQuick.Templates as T

T.Button {
    id: button

    required property Tokens tokens
    property bool primary: false
    // The arrow keys are on this button.
    property bool active: false
    // An icon to show instead of the text, which is then only read aloud.
    property string symbol: ""

    implicitWidth: symbol ? tokens.iconButtonSize : label.implicitWidth + 2 * tokens.spaceExtraLarge
    implicitHeight: symbol ? tokens.iconButtonSize : tokens.buttonHeight
    focusPolicy: Qt.NoFocus
    opacity: enabled ? 1 : 0.5
    Accessible.name: text

    background: Rectangle {
        radius: height / 2
        color: {
            if (button.primary)
                return button.down || button.hovered ? Qt.darker(button.tokens.accent, 1.08) : button.tokens.accent;
            return button.down || button.hovered ? button.tokens.cardHover : button.tokens.card;
        }
        border.width: button.active ? button.tokens.focusRing : button.primary ? 0 : 1
        border.color: button.active ? button.tokens.text : button.down ? button.tokens.accent : button.tokens.border

        Behavior on color {
            ColorAnimation {
                duration: button.tokens.durationFast
            }
        }
    }

    contentItem: Item {
        Text {
            id: label
            anchors.centerIn: parent
            visible: button.symbol === ""
            text: button.text
            textFormat: Text.PlainText
            color: button.primary ? button.tokens.accentText : button.tokens.text
            font.pixelSize: button.tokens.fontBody
        }
        Symbol {
            anchors.centerIn: parent
            width: button.tokens.iconSize
            height: button.tokens.iconSize
            visible: button.symbol !== ""
            path: button.symbol
            color: label.color
        }
    }

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }
}
