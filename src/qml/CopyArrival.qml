import QtQuick

// Shows that a copy came from another device: a card with that device drops out
// of the bar and then merges back into it.
OverlayWindow {
    id: arrival

    required property Tokens tokens

    // The card is the bar again.
    signal merged

    function arrive(kind: int): void {
        animation.stop();
        picture.kind = kind;
        visible = true;
        animation.start();
    }

    function cancel(): void {
        animation.stop();
        visible = false;
    }

    // Docks where the bar does, so the card starts and ends exactly on the strip.
    ignoresPointer: true
    width: tokens.stripActiveWidth
    height: tokens.arrivalTop + tokens.arrivalHeight

    Rectangle {
        id: card
        objectName: "arrivalCard"

        // 0 is the lit strip, 1 the card below it.
        property real out: 0
        readonly property real grown: Math.min(1, out)

        anchors.horizontalCenter: parent.horizontalCenter
        y: arrival.tokens.arrivalTop * out
        width: arrival.tokens.stripActiveWidth + (arrival.tokens.arrivalWidth - arrival.tokens.stripActiveWidth) * grown
        height: arrival.tokens.stripHeight + (arrival.tokens.arrivalHeight - arrival.tokens.stripHeight) * grown
        radius: Math.min(arrival.tokens.radiusCard, height / 2)
        color: Qt.tint(arrival.tokens.accent, Qt.alpha(arrival.tokens.surface, grown))
        border.width: 2
        border.color: arrival.tokens.accent

        DevicePicture {
            id: picture
            objectName: "arrivalPicture"
            anchors.centerIn: parent
            tokens: arrival.tokens
            kind: DeviceKind.Unknown
            lit: true
            opacity: card.grown * card.grown
            scale: card.grown
        }
    }

    SequentialAnimation {
        id: animation

        NumberAnimation {
            target: card
            property: "out"
            from: 0
            to: 1
            duration: arrival.tokens.durationArrival
            easing.type: Easing.OutCubic
        }
        PauseAnimation {
            duration: arrival.tokens.durationArrivalShown
        }
        // The same curve as a dragged copy flying into the bar.
        NumberAnimation {
            target: card
            property: "out"
            to: 0
            duration: arrival.tokens.durationFlight
            easing.type: Easing.InCubic
        }
        ScriptAction {
            script: {
                arrival.visible = false;
                arrival.merged();
            }
        }
    }
}
