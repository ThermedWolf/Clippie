import QtQuick

// A copy with the number that pastes it. Without a text, the number is all there is.
Rectangle {
    id: card

    required property Tokens tokens
    required property int number
    required property string preview

    radius: Math.min(tokens.radiusCard, height / 2)
    color: tokens.card
    border.width: 1
    border.color: tokens.border
    clip: true

    Accessible.role: Accessible.ListItem
    Accessible.name: number + ". " + preview

    KeyCap {
        id: cap
        x: card.tokens.spaceMedium
        y: card.tokens.spaceMedium
        visible: card.preview !== ""
        tokens: card.tokens
        text: card.number
    }
    Text {
        anchors {
            left: cap.right
            right: parent.right
            top: parent.top
            bottom: parent.bottom
            margins: card.tokens.spaceMedium
            topMargin: card.tokens.spaceMedium + card.tokens.spaceSmall
        }
        visible: card.preview !== ""
        // Copied text is never interpreted as markup.
        textFormat: Text.PlainText
        text: card.preview
        color: card.tokens.text
        font.pixelSize: card.tokens.fontBody
        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
        elide: Text.ElideRight
        clip: true
    }
    Text {
        anchors.centerIn: parent
        visible: card.preview === ""
        textFormat: Text.PlainText
        text: card.number
        color: card.tokens.text
        font.pixelSize: card.tokens.fontHeading
        font.weight: Font.DemiBold
    }
}
