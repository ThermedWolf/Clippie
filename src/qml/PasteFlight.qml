import QtQuick

// Shows where a paste goes: its card flies from `from` into the middle of the
// window, and disappears there.
HintCard {
    id: flight

    required property rect from
    required property point target

    readonly property bool numberOnly: preview === ""
    readonly property int endWidth: numberOnly ? tokens.numberCardSize : tokens.flightMinWidth
    readonly property int endHeight: numberOnly ? tokens.numberCardSize : tokens.flightMinHeight

    signal landed

    // Follows the middle of the card, so growing or shrinking does not bend the path.
    property real middleX: from.x + from.width / 2
    property real middleY: from.y + from.height / 2

    x: middleX - width / 2
    y: middleY - height / 2
    width: from.width
    height: from.height
    color: tokens.surface
    border.width: 2
    border.color: tokens.accent

    SequentialAnimation {
        running: true
        onFinished: flight.landed()

        ParallelAnimation {
            // The different easings sideways and downward are what bend the path.
            NumberAnimation {
                target: flight
                property: "middleX"
                to: flight.target.x
                duration: flight.tokens.durationFlight
                easing.type: Easing.InOutSine
            }
            NumberAnimation {
                target: flight
                property: "middleY"
                to: flight.target.y
                duration: flight.tokens.durationFlight
                easing.type: Easing.InOutCubic
            }
            // A number has to be readable early on; a card keeps its text for a while.
            NumberAnimation {
                target: flight
                property: "width"
                to: flight.endWidth
                duration: flight.tokens.durationFlight
                easing.type: flight.numberOnly ? Easing.OutCubic : Easing.InOutSine
            }
            NumberAnimation {
                target: flight
                property: "height"
                to: flight.endHeight
                duration: flight.tokens.durationFlight
                easing.type: flight.numberOnly ? Easing.OutCubic : Easing.InOutSine
            }
        }
        ParallelAnimation {
            NumberAnimation {
                target: flight
                property: "opacity"
                to: 0
                duration: flight.tokens.durationLanding
            }
            NumberAnimation {
                target: flight
                property: "scale"
                to: 0.6
                duration: flight.tokens.durationLanding
                easing.type: Easing.InCubic
            }
        }
    }
}
