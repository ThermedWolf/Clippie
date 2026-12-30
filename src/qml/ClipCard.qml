import QtQuick

// One copy: the start of its text, its image or the names of its files, and when it was copied. A private one stays hidden.
Rectangle {
    id: card

    required property Tokens tokens
    required property string preview
    required property date copiedAt
    required property bool isPrivate
    required property int privateLength
    // Where to load it from, or empty for text.
    required property string image
    required property size imageSize
    // 0 for any other copy.
    required property int fileCount
    required property real fileSize
    property bool showsLength: true
    required property bool selected

    signal clicked

    radius: tokens.radiusCard
    color: hover.hovered ? tokens.cardHover : tokens.card
    border.width: selected ? 2 : 1
    border.color: selected ? tokens.accent : tokens.border

    Accessible.role: Accessible.ListItem
    Accessible.name: {
        if (image !== "")
            return qsTr("Image") + ", " + details.text;
        if (fileCount > 0)
            return (fileCount > 1 ? qsTr("Files") : qsTr("File")) + ", " + preview + ", " + details.text;
        return isPrivate ? qsTr("Private copy") + ", " + details.text : preview;
    }
    Accessible.selected: selected
    Accessible.onPressAction: card.clicked()

    HiddenText {
        objectName: "hiddenText"
        x: card.tokens.spaceLarge
        y: card.tokens.spaceMedium
        visible: card.isPrivate
        tokens: card.tokens
    }
    FileSymbol {
        id: fileSymbol
        objectName: "fileSymbol"
        x: card.tokens.spaceLarge
        y: card.tokens.spaceMedium
        visible: card.fileCount > 0
        tokens: card.tokens
    }
    Text {
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            bottom: details.top
            margins: card.tokens.spaceMedium
            leftMargin: card.tokens.spaceLarge + (fileSymbol.visible ? fileSymbol.width + card.tokens.spaceMedium : 0)
            rightMargin: card.tokens.spaceLarge
            bottomMargin: card.tokens.spaceSmall
        }
        visible: !card.isPrivate
        // Copied text is never interpreted as markup.
        textFormat: Text.PlainText
        text: card.preview
        color: card.tokens.text
        font.pixelSize: card.tokens.fontBody
        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
        elide: Text.ElideRight
        clip: true
    }

    ImagePreview {
        objectName: "imagePreview"
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            bottom: details.top
            margins: card.tokens.spaceMedium
            leftMargin: card.tokens.spaceLarge
            rightMargin: card.tokens.spaceLarge
            bottomMargin: card.tokens.spaceSmall
        }
        source: card.image
    }

    CopyDetails {
        id: details
        objectName: "copyDetails"
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
            margins: card.tokens.spaceMedium
            leftMargin: card.tokens.spaceLarge
            rightMargin: card.tokens.spaceLarge
        }
        tokens: card.tokens
        copiedAt: card.copiedAt
        imageSize: card.imageSize
        fileCount: card.fileCount
        fileSize: card.fileSize
        length: card.isPrivate && card.showsLength ? card.privateLength : 0
    }

    HoverHandler {
        id: hover
        cursorShape: Qt.PointingHandCursor
    }
    TapHandler {
        onTapped: card.clicked()
    }
}
