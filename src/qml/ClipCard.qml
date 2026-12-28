import QtQuick

// One saved copy: the start of its text and when it was copied.
Rectangle {
    id: card

    required property Tokens tokens
    required property string preview
    required property date copiedAt
    required property bool selected

    signal clicked

    function copiedLabel(moment: date): string {
        const isToday = moment.toDateString() === new Date().toDateString();
        return isToday ? moment.toLocaleTimeString(Qt.locale(), Locale.ShortFormat) : moment.toLocaleDateString(Qt.locale(), Locale.ShortFormat);
    }

    radius: tokens.radiusCard
    color: hover.hovered ? tokens.cardHover : tokens.card
    border.width: selected ? 2 : 1
    border.color: selected ? tokens.accent : tokens.border

    Accessible.role: Accessible.ListItem
    Accessible.name: preview
    Accessible.selected: selected
    Accessible.onPressAction: card.clicked()

    Text {
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            bottom: time.top
            margins: card.tokens.spaceMedium
            leftMargin: card.tokens.spaceLarge
            rightMargin: card.tokens.spaceLarge
            bottomMargin: card.tokens.spaceSmall
        }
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
        id: time
        anchors {
            left: parent.left
            bottom: parent.bottom
            margins: card.tokens.spaceMedium
            leftMargin: card.tokens.spaceLarge
        }
        textFormat: Text.PlainText
        text: card.copiedLabel(card.copiedAt)
        color: card.tokens.textMuted
        font.pixelSize: card.tokens.fontMeta
    }

    HoverHandler {
        id: hover
        cursorShape: Qt.PointingHandCursor
    }
    TapHandler {
        onTapped: card.clicked()
    }
}
