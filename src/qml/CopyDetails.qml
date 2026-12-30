import QtQuick

// When a copy was made, for a private one how long it is, and for an image or files how large.
Text {
    id: details

    required property Tokens tokens
    required property date copiedAt
    // In characters, or 0 to leave it out.
    property int length: 0
    // Of an image, in pixels.
    property size imageSize
    property int fileCount: 0
    // In bytes, or negative when it is not known.
    property real fileSize: -1

    readonly property string moment: {
        const isToday = copiedAt.toDateString() === new Date().toDateString();
        return isToday ? copiedAt.toLocaleTimeString(Qt.locale(), Locale.ShortFormat) : copiedAt.toLocaleDateString(Qt.locale(), Locale.ShortFormat);
    }
    readonly property string lengthText: length === 1 ? qsTr("1 character") : qsTr("%1 characters").arg(length)

    readonly property string filesText: {
        const parts = fileCount > 1 ? [qsTr("%1 files").arg(fileCount)] : [];
        if (fileSize >= 0)
            parts.push(Qt.locale().formattedDataSize(fileSize, 1, Locale.DataSizeTraditionalFormat));
        return parts.concat(moment).join(" · ");
    }

    textFormat: Text.PlainText
    text: {
        if (fileCount > 0)
            return filesText;
        if (imageSize.width > 0)
            return imageSize.width + " × " + imageSize.height + " · " + moment;
        return length > 0 ? lengthText + " · " + moment : moment;
    }
    color: tokens.textMuted
    font.pixelSize: tokens.fontMeta
    elide: Text.ElideRight
}
