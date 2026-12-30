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
    // Where to load it from, or empty for text.
    property string image: ""
    property size imageSize
    // 0 for any other copy.
    property int fileCount: 0
    property real fileSize: -1

    readonly property bool numberOnly: preview === "" && !isPrivate && image === ""
    // The part of the preview that fits, about, and where it is on this card: from the
    // middle of the first row to that of the last one.
    readonly property string shownText: label.truncated ? preview.slice(0, label.lineCount * Math.round(2 * label.width / label.font.pixelSize)) : preview
    readonly property real rowHeight: label.contentHeight / Math.max(1, label.lineCount)
    readonly property rect textArea: Qt.rect(label.x, label.y + rowHeight / 2, label.contentWidth, label.contentHeight - rowHeight)

    radius: Math.min(tokens.radiusCard, height / 2)
    color: tokens.card
    border.width: 1
    border.color: tokens.border
    clip: true

    Accessible.role: Accessible.ListItem
    Accessible.name: {
        if (image !== "")
            return number + ". " + qsTr("Image") + ", " + details.text;
        if (fileCount > 0)
            return number + ". " + (fileCount > 1 ? qsTr("Files") : qsTr("File")) + ", " + preview + ", " + details.text;
        return number + ". " + (isPrivate ? qsTr("Private copy") + ", " + details.text : preview);
    }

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
    FileSymbol {
        id: fileSymbol
        objectName: "fileSymbol"
        anchors.left: cap.right
        anchors.leftMargin: card.tokens.spaceMedium
        anchors.verticalCenter: cap.verticalCenter
        visible: card.fileCount > 0
        tokens: card.tokens
    }
    ImagePreview {
        objectName: "imagePreview"
        anchors {
            left: cap.right
            right: parent.right
            top: parent.top
            bottom: parent.bottom
            margins: card.tokens.spaceMedium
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
        }
        visible: card.isPrivate
        tokens: card.tokens
        copiedAt: card.copiedAt
        imageSize: card.imageSize
        fileCount: card.fileCount
        fileSize: card.fileSize
        length: card.privateLength
    }
    Text {
        id: label
        anchors {
            left: fileSymbol.visible ? fileSymbol.right : cap.right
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
