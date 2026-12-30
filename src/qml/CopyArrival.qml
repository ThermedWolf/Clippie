import QtQuick

// Shows that a copy came from another device: a card with that device comes
// out of the bar and then merges back into it. With the history open, it does
// so at the side of the history. For a friend's device the card also has its name.
OverlayWindow {
    id: arrival

    required property Tokens tokens
    required property Dock dock
    // The bar's panel as it is now, also halfway its own animation.
    required property size panelSize
    // Next to the open history instead of the resting bar.
    property bool besideHistory: false
    property string friendName: ""
    // How far the card is from the history when at rest.
    readonly property int besideGap: tokens.spaceMedium
    // The room this window needs at the side of the history.
    readonly property int besideRoom: besideGap + tokens.arrivalNamedWidth
    readonly property int cardWidth: friendName === "" ? tokens.arrivalWidth : Math.min(tokens.arrivalNamedWidth, picture.width + Math.ceil(nameSize.advanceWidth) + tokens.spaceMedium + 2 * tokens.spaceExtraLarge)

    // The card is about to be the bar again.
    signal merged

    // A next copy takes over the card where it is.
    function arrive(kind: int, barSide: int, accent: string, friend: string, beside: bool): void {
        animation.stop();
        picture.kind = kind;
        picture.barSide = barSide;
        picture.accent = accent;
        friendName = friend;
        besideHistory = beside;
        visible = true;
        animation.start();
    }

    function cancel(): void {
        animation.stop();
        visible = false;
        card.out = 0;
    }

    // Docks where the bar does, so the card starts and ends exactly on the panel.
    ignoresPointer: true
    // The open history is there as well.
    aboveFullscreen: besideHistory
    edge: dock.side

    TextMetrics {
        id: nameSize
        font: label.font
        text: arrival.friendName
    }

    Rectangle {
        id: card
        objectName: "arrivalCard"

        // 0 is the lit strip or the side of the history, 1 the card next to it.
        property real out: 0
        readonly property real grown: Math.min(1, out)

        readonly property real startWidth: arrival.besideHistory ? arrival.dock.thickness : arrival.panelSize.width
        readonly property real startHeight: arrival.besideHistory ? arrival.tokens.arrivalHeight : arrival.panelSize.height
        readonly property real stripGap: (arrival.dock.thickness + arrival.tokens.spaceMedium) * out

        x: arrival.besideHistory ? besideX() : arrival.dock.placeX(arrival.width, width, stripGap)
        y: arrival.besideHistory ? arrival.dock.placeY(arrival.height, arrival.panelSize.height, 0) + (arrival.panelSize.height - height) / 2 : arrival.dock.placeY(arrival.height, height, stripGap)
        width: startWidth + (arrival.cardWidth - startWidth) * grown
        height: startHeight + (arrival.tokens.arrivalHeight - startHeight) * grown
        radius: Math.min(arrival.tokens.radiusCard, width / 2, height / 2)
        color: Qt.tint(arrival.tokens.accent, Qt.alpha(arrival.tokens.surface, grown))
        border.width: 2
        border.color: arrival.tokens.accent

        // On the right of the history, or on the left when the bar is at the right edge.
        // It starts just inside, and on a narrow screen it stays partly over the history.
        function besideX(): real {
            const panelX = arrival.dock.placeX(arrival.width, arrival.panelSize.width, 0);
            const distance = arrival.besideGap * out - startWidth * (1 - out);
            if (arrival.dock.side === Qt.RightEdge)
                return Math.max(0, panelX - width - distance);
            return Math.min(arrival.width - width, panelX + arrival.panelSize.width + distance);
        }

        Item {
            anchors.centerIn: parent
            width: arrival.cardWidth - 2 * arrival.tokens.spaceExtraLarge
            height: picture.height
            opacity: card.grown * card.grown
            scale: card.grown

            DevicePicture {
                id: picture
                objectName: "arrivalPicture"
                tokens: arrival.tokens
                kind: DeviceKind.Unknown
                lit: true
            }
            SettingsText {
                id: label
                objectName: "arrivalName"
                anchors {
                    left: picture.right
                    leftMargin: arrival.tokens.spaceMedium
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                }
                tokens: arrival.tokens
                text: arrival.friendName
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
            }
        }
    }

    SequentialAnimation {
        id: animation

        NumberAnimation {
            target: card
            property: "out"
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
                arrival.merged();
                arrival.visible = false;
            }
        }
    }
}
