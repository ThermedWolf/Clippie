pragma ComponentBehavior: Bound

import QtQuick

// Letters that fly to one place, in quick succession. They leave as soon as this exists.
Item {
    id: flock

    required property Tokens tokens
    required property list<flyingLetter> letters
    required property point to
    // Equal ones make a straight path, different ones bend it.
    property int easingX: Easing.InOutSine
    property int easingY: Easing.InOutSine
    property real endScale: 1

    // A long text goes faster, so it does not take longer.
    readonly property int step: Math.min(tokens.durationLetterStep, tokens.durationLetters / Math.max(1, letters.length))

    // One of them is there,
    signal letterLanded
    // the last one has left,
    signal departed
    // and all of them are gone.
    signal landed

    SequentialAnimation {
        running: true
        onFinished: flock.landed()

        PauseAnimation {
            duration: Math.max(0, flock.letters.length - 1) * flock.step
        }
        ScriptAction {
            script: flock.departed()
        }
        PauseAnimation {
            duration: flock.tokens.durationFlight + flock.tokens.durationLanding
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
                ParallelAnimation {
                    NumberAnimation {
                        target: letter
                        property: "middleX"
                        to: flock.to.x
                        duration: flock.tokens.durationFlight
                        easing.type: flock.easingX
                    }
                    NumberAnimation {
                        target: letter
                        property: "middleY"
                        to: flock.to.y
                        duration: flock.tokens.durationFlight
                        easing.type: flock.easingY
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
