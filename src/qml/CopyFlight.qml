import QtQuick

// Shows where a dragged selection went: a card lifts off it and curves up into the bar.
OverlayWindow {
    id: flight

    required property Tokens tokens
    property string text: ""
    property rect from

    // `area` is in desktop coordinates; this window covers one screen.
    function fly(copied: string, area: rect): void {
        const screenArea = Qt.rect(scene.Screen.virtualX, scene.Screen.virtualY, width, height);
        const middle = Qt.point(area.x + area.width / 2, area.y + area.height / 2);
        const onThisScreen = middle.x >= screenArea.x && middle.x < screenArea.x + width && middle.y >= screenArea.y && middle.y < screenArea.y + height;
        if (!onThisScreen)
            return;
        const cardWidth = Math.max(tokens.flightMinWidth, Math.min(tokens.flightMaxWidth, area.width));
        const cardHeight = Math.max(tokens.flightMinHeight, Math.min(tokens.flightMaxHeight, area.height));
        animation.stop();
        text = copied.slice(0, 300).trim();
        from = Qt.rect(middle.x - screenArea.x - cardWidth / 2, middle.y - screenArea.y - cardHeight / 2, cardWidth, cardHeight);
        visible = true;
        animation.start();
    }

    coversScreen: true
    ignoresPointer: true
    width: scene.Screen.width
    height: scene.Screen.height

    Item {
        id: scene
        anchors.fill: parent

        Rectangle {
            id: card
            objectName: "flightCard"
            clip: true
            radius: Math.min(flight.tokens.radiusCard, height / 2)
            color: flight.tokens.surface
            border.width: 2
            border.color: flight.tokens.accent

            Text {
                id: label
                x: flight.tokens.spaceLarge
                y: flight.tokens.spaceSmall
                width: flight.from.width - 2 * flight.tokens.spaceLarge
                height: flight.from.height - 2 * flight.tokens.spaceSmall
                verticalAlignment: Text.AlignVCenter
                textFormat: Text.PlainText
                text: flight.text
                color: flight.tokens.text
                font.pixelSize: flight.tokens.fontBody
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                elide: Text.ElideRight
            }
        }
    }

    SequentialAnimation {
        id: animation

        PropertyAction {
            targets: [card, label]
            property: "opacity"
            value: 1
        }
        // The different easings sideways and upward are what bend the path.
        ParallelAnimation {
            NumberAnimation {
                target: card
                property: "x"
                from: flight.from.x
                to: (flight.width - flight.tokens.stripActiveWidth) / 2
                duration: flight.tokens.durationFlight
                easing.type: Easing.InOutSine
            }
            NumberAnimation {
                target: card
                property: "y"
                from: flight.from.y
                to: flight.tokens.flightTargetY
                duration: flight.tokens.durationFlight
                easing.type: Easing.InCubic
            }
            NumberAnimation {
                target: card
                property: "width"
                from: flight.from.width
                to: flight.tokens.stripActiveWidth
                duration: flight.tokens.durationFlight
                easing.type: Easing.InOutSine
            }
            NumberAnimation {
                target: card
                property: "height"
                from: flight.from.height
                to: flight.tokens.stripHeight
                duration: flight.tokens.durationFlight
                easing.type: Easing.InCubic
            }
            NumberAnimation {
                target: label
                property: "opacity"
                to: 0
                duration: flight.tokens.durationFlight
                easing.type: Easing.InQuad
            }
        }
        NumberAnimation {
            target: card
            property: "opacity"
            to: 0
            duration: flight.tokens.durationFast
        }
        PropertyAction {
            target: flight
            property: "visible"
            value: false
        }
        ScriptAction {
            script: flight.text = ""
        }
    }
}
