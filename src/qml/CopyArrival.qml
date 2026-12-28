import QtQuick

// Shows that a copy came from another device: a card with that device comes
// out of the bar and then merges back into it.
OverlayWindow {
    id: arrival

    required property Tokens tokens
    required property Dock dock
    // From the bar's edge to the card at rest.
    readonly property int gap: dock.thickness + tokens.spaceMedium
    readonly property int stripWidth: dock.upright ? dock.thickness : tokens.stripActiveLength
    readonly property int stripHeight: dock.upright ? tokens.stripActiveLength : dock.thickness

    // The card is the bar again.
    signal merged

    function arrive(kind: int, barSide: int): void {
        animation.stop();
        picture.kind = kind;
        picture.barSide = barSide;
        visible = true;
        animation.start();
    }

    function cancel(): void {
        animation.stop();
        visible = false;
    }

    // Docks where the bar does, so the card starts and ends exactly on the strip.
    ignoresPointer: true
    edge: dock.side
    width: dock.upright ? gap + tokens.arrivalWidth : tokens.stripActiveLength
    height: dock.upright ? tokens.stripActiveLength : gap + tokens.arrivalHeight

    Rectangle {
        id: card
        objectName: "arrivalCard"

        // 0 is the lit strip, 1 the card next to it.
        property real out: 0
        readonly property real grown: Math.min(1, out)

        x: arrival.dock.placeX(arrival.width, width, arrival.gap * out)
        y: arrival.dock.placeY(arrival.height, height, arrival.gap * out)
        width: arrival.stripWidth + (arrival.tokens.arrivalWidth - arrival.stripWidth) * grown
        height: arrival.stripHeight + (arrival.tokens.arrivalHeight - arrival.stripHeight) * grown
        radius: Math.min(arrival.tokens.radiusCard, width / 2, height / 2)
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
