import QtQuick

// A copy with the number that pastes it. A private one stays hidden, and without any
// text the number is all there is.
Rectangle {
    id: card

    required property Tokens tokens
    required property int number
    required property string preview
    property bool isPrivate: false
    property date copiedAt
    // Of a private copy, or 0 to leave it out.
    property int privateLength: 0

    readonly property bool numberOnly: preview === "" && !isPrivate

    radius: Math.min(tokens.radiusCard, height / 2)
    color: tokens.card
    border.width: 1
    border.color: tokens.border
    clip: true

    Accessible.role: Accessible.ListItem
    Accessible.name: number + ". " + (isPrivate ? qsTr("Private copy") + ", " + details.text : preview)

    KeyCap {
        id: cap
        x: card.tokens.spaceMedium
        y: card.tokens.spaceMedium
        visible: !card.numberOnly
        tokens: card.tokens
        text: card.number
    }
    HiddenText {
        objectName: "hiddenText"
        anchors.left: cap.right
        anchors.leftMargin: card.tokens.spaceMedium
        anchors.verticalCenter: cap.verticalCenter
        visible: card.isPrivate
        tokens: card.tokens
    }
    CopyDetails {
        id: details
        objectName: "copyDetails"
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
            margins: card.tokens.spaceMedium
        }
        visible: card.isPrivate
        tokens: card.tokens
        copiedAt: card.copiedAt
        length: card.privateLength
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
        visible: card.numberOnly
        textFormat: Text.PlainText
        text: card.number
        color: card.tokens.text
        font.pixelSize: card.tokens.fontHeading
        font.weight: Font.DemiBold
    }
}
