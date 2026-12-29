pragma ComponentBehavior: Bound

import QtQuick

// Shows where a dragged selection went: it flies from its place on the screen into the bar.
OverlayWindow {
    id: flight

    required property Tokens tokens
    required property Dock dock
    // One of Settings.FlightStyle.
    required property int style
    property string text: ""
    property rect area

    // `selected` is in desktop coordinates; this window covers one screen.
    function fly(copied: string, selected: rect): void {
        const place = Qt.rect(selected.x - scene.Screen.virtualX, selected.y - scene.Screen.virtualY, selected.width, selected.height);
        const middle = Qt.point(place.x + place.width / 2, place.y + place.height / 2);
        const onThisScreen = middle.x >= 0 && middle.x < width && middle.y >= 0 && middle.y < height;
        if (!onThisScreen)
            return;
        copy.active = false; // A next copy takes over from the one that still flies.
        text = copied;
        area = place;
        visible = true;
        copy.active = true;
    }

    function end(): void {
        copy.active = false;
        visible = false;
        text = "";
    }

    coversScreen: true
    ignoresPointer: true
    width: scene.Screen.width
    height: scene.Screen.height

    Item {
        id: scene
        anchors.fill: parent

        // Only exists during the flight, which starts as soon as it does.
        Loader {
            id: copy
            // Not from the scene, which has no size yet when the window shows for the first time.
            width: flight.width
            height: flight.height
            active: false
            sourceComponent: flight.style === Settings.Card ? card : letters
        }
        Connections {
            target: copy.item
            function onLanded() {
                flight.end();
            }
        }
    }

    Component {
        id: letters
        CopyLetters {
            tokens: flight.tokens
            dock: flight.dock
            text: flight.text
            area: flight.area
        }
    }
    Component {
        id: card
        CopyCard {
            tokens: flight.tokens
            dock: flight.dock
            text: flight.text
            area: flight.area
        }
    }
}
