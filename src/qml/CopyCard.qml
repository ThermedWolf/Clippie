import QtQuick

// A new copy on its way to the bar as a card: it lifts off the text and curves into the bar.
Item {
    id: copy

    required property Tokens tokens
    required property Dock dock
    required property string text
    // Where the text was selected.
    required property rect area

    readonly property rect from: {
        const width = Math.max(tokens.flightMinWidth, Math.min(tokens.flightMaxWidth, area.width));
        const height = Math.max(tokens.flightMinHeight, Math.min(tokens.flightMaxHeight, area.height));
        return Qt.rect(area.x + (area.width - width) / 2, area.y + (area.height - height) / 2, width, height);
    }
    readonly property rect to: dock.litStrip(width, height)

    signal landed

    Rectangle {
        id: card
        objectName: "flightCard"
        x: copy.from.x
        y: copy.from.y
        width: copy.from.width
        height: copy.from.height
        clip: true
        radius: Math.min(copy.tokens.radiusCard, width / 2, height / 2)
        color: copy.tokens.surface
        border.width: 2
        border.color: copy.tokens.accent

        Text {
            id: label
            x: copy.tokens.spaceLarge
            y: copy.tokens.spaceSmall
            width: copy.from.width - 2 * copy.tokens.spaceLarge
            height: copy.from.height - 2 * copy.tokens.spaceSmall
            verticalAlignment: Text.AlignVCenter
            textFormat: Text.PlainText
            text: copy.text.slice(0, 300).trim()
            color: copy.tokens.text
            font.pixelSize: copy.tokens.fontBody
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            elide: Text.ElideRight
        }
    }

    SequentialAnimation {
        running: true
        onFinished: copy.landed()

        // The different easings along the bar and towards it are what bend the path.
        ParallelAnimation {
            NumberAnimation {
                target: card
                property: "x"
                to: copy.to.x
                duration: copy.tokens.durationFlight
                easing.type: copy.dock.upright ? Easing.InCubic : Easing.InOutSine
            }
            NumberAnimation {
                target: card
                property: "y"
                to: copy.to.y
                duration: copy.tokens.durationFlight
                easing.type: copy.dock.upright ? Easing.InOutSine : Easing.InCubic
            }
            NumberAnimation {
                target: card
                property: "width"
                to: copy.to.width
                duration: copy.tokens.durationFlight
                easing.type: copy.dock.upright ? Easing.InCubic : Easing.InOutSine
            }
            NumberAnimation {
                target: card
                property: "height"
                to: copy.to.height
                duration: copy.tokens.durationFlight
                easing.type: copy.dock.upright ? Easing.InOutSine : Easing.InCubic
            }
            NumberAnimation {
                target: label
                property: "opacity"
                to: 0
                duration: copy.tokens.durationFlight
                easing.type: Easing.InQuad
            }
        }
        NumberAnimation {
            target: card
            property: "opacity"
            to: 0
            duration: copy.tokens.durationFast
        }
    }
}
