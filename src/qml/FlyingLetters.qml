pragma ComponentBehavior: Bound

import QtQuick

// Letters that fly to one place, in quick succession. They leave as soon as this exists.
Item {
    id: flock

    required property Tokens tokens
    required property list<flyingLetter> letters
    required property point to
    // On the way to a bar on the left or right they first go up or down.
    property bool upright: false
    property real endScale: 1

    // A long text goes faster, so it does not take longer.
    readonly property int step: Math.min(tokens.durationLetterStep, tokens.durationLetters / Math.max(1, letters.length))

    // One of them is there,
    signal letterLanded
    // and all of them are gone.
    signal landed

    SequentialAnimation {
        running: true
        onFinished: flock.landed()

        PauseAnimation {
            duration: Math.max(0, flock.letters.length - 1) * flock.step + flock.tokens.durationFlight + flock.tokens.durationLanding
        }
    }

    Repeater {
        model: flock.letters

        delegate: Text {
            id: letter
            objectName: "flyingLetter"

            required property int index
            required property flyingLetter modelData
            property real middleX: modelData.place.x
            property real middleY: modelData.place.y

            x: middleX - width / 2
            y: middleY - height / 2
            opacity: 0
            textFormat: Text.PlainText
            text: modelData.text
            // Readable over any app.
            color: flock.tokens.text
            style: Text.Outline
            styleColor: flock.tokens.surface
            font.pixelSize: modelData.fontSize
            font.weight: Font.DemiBold

            SequentialAnimation {
                running: true

                // It only shows once it leaves: the text it comes from is still there.
                PauseAnimation {
                    duration: letter.index * flock.step
                }
                PropertyAction {
                    target: letter
                    property: "opacity"
                    value: 1
                }
                // The different easings along the bar and towards it are what bend the path.
                ParallelAnimation {
                    NumberAnimation {
                        target: letter
                        property: "middleX"
                        to: flock.to.x
                        duration: flock.tokens.durationFlight
                        easing.type: flock.upright ? Easing.InCubic : Easing.InOutSine
                    }
                    NumberAnimation {
                        target: letter
                        property: "middleY"
                        to: flock.to.y
                        duration: flock.tokens.durationFlight
                        easing.type: flock.upright ? Easing.InOutSine : Easing.InCubic
                    }
                    NumberAnimation {
                        target: letter
                        property: "scale"
                        to: flock.endScale
                        duration: flock.tokens.durationFlight
                        easing.type: Easing.InCubic
                    }
                }
                ScriptAction {
                    script: flock.letterLanded()
                }
                NumberAnimation {
                    target: letter
                    property: "opacity"
                    to: 0
                    duration: flock.tokens.durationLetterLanding
                }
            }
        }
    }
}
