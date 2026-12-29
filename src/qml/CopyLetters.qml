import QtQuick

// A new copy on its way to the bar as letters, which the bar eats one by one.
Item {
    id: copy

    required property Tokens tokens
    required property Dock dock
    required property string text
    // Where the text was selected.
    required property rect area

    readonly property rect strip: dock.litStrip(width, height)

    signal landed

    FlyingLetters {
        tokens: copy.tokens
        letters: LetterPlaces.over(copy.text, copy.area, copy.tokens.mostLetters)
        to: Qt.point(copy.strip.x + copy.strip.width / 2, copy.strip.y + copy.strip.height / 2)
        // First along the bar, then faster and faster into it.
        easingX: copy.dock.upright ? Easing.InCubic : Easing.InOutSine
        easingY: copy.dock.upright ? Easing.InOutSine : Easing.InCubic
        endScale: copy.tokens.scaleEatenLetter
        onLetterLanded: {
            mouth.visible = true;
            bite.restart();
        }
        onLanded: copy.landed()
    }

    // Lies over the lit bar and gets thicker with every letter. The bar cannot do that
    // itself: on Windows its window shows nothing outside the resting bar.
    Rectangle {
        id: mouth
        objectName: "mouth"

        property real fullness: 0
        readonly property real extra: fullness * copy.tokens.mouthGrowth

        x: copy.dock.placeX(copy.width, width, copy.dock.panelGap)
        y: copy.dock.placeY(copy.height, height, copy.dock.panelGap)
        width: copy.strip.width + (copy.dock.upright ? extra : 0)
        height: copy.strip.height + (copy.dock.upright ? 0 : extra)
        radius: Math.min(width, height) / 2
        visible: false
        color: copy.tokens.accent

        SequentialAnimation {
            id: bite

            NumberAnimation {
                target: mouth
                property: "fullness"
                to: 1
                duration: copy.tokens.durationBite
                easing.type: Easing.OutQuad
            }
            NumberAnimation {
                target: mouth
                property: "fullness"
                to: 0
                duration: copy.tokens.durationSwallow
                easing.type: Easing.InOutSine
            }
        }
    }
}
