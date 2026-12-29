pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T

// One way a copy or a paste can fly, to choose it. A small screen above its name plays the
// real animation while the user points at it, and once when it is chosen or gets the focus.
T.AbstractButton {
    id: tile

    required property Tokens tokens
    required property Dock dock
    // One of Settings.FlightStyle.
    required property int style
    required property bool chosen
    property bool pastes: false

    readonly property string example: qsTr("Some copied text")

    // From the start again when it plays already.
    function play(): void {
        flight.active = false;
        flight.active = true;
    }

    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding
    padding: tokens.spaceMedium
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.5
    Accessible.role: Accessible.RadioButton
    Accessible.name: text
    Accessible.description: qsTr("Plays an example")
    Accessible.checkable: true
    Accessible.checked: chosen
    onHoveredChanged: if (hovered)
        play()
    onVisualFocusChanged: if (visualFocus)
        play()
    onClicked: play()

    Timer {
        running: tile.hovered && !flight.active
        interval: tile.tokens.durationPreviewRest
        onTriggered: tile.play()
    }
    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }

    background: Rectangle {
        radius: tile.tokens.radiusCard
        color: tile.hovered ? tile.tokens.cardHover : tile.tokens.card
        border.width: tile.chosen || tile.visualFocus ? tile.tokens.focusRing : 1
        border.color: {
            if (tile.visualFocus)
                return tile.tokens.text;
            return tile.chosen ? tile.tokens.accent : tile.tokens.border;
        }
    }

    contentItem: Column {
        spacing: tile.tokens.spaceMedium

        Rectangle {
            id: frame
            width: parent.width
            height: Math.round(width * tile.tokens.previewHeight / tile.tokens.previewWidth)
            radius: tile.tokens.spaceSmall
            color: tile.tokens.surface
            clip: true

            Item {
                id: screen
                objectName: "previewScreen"

                readonly property rect strip: tile.dock.litStrip(width, height)

                width: tile.tokens.previewWidth
                height: tile.tokens.previewHeight
                scale: frame.width / width
                transformOrigin: Item.TopLeft

                // The panel of the desktop, which the bar keeps clear of.
                Rectangle {
                    y: tile.dock.placeY(parent.height, height, 0)
                    width: parent.width
                    height: tile.dock.upright ? 0 : tile.dock.panelGap
                    color: tile.tokens.card
                }
                Rectangle {
                    x: screen.strip.x
                    y: screen.strip.y
                    width: screen.strip.width
                    height: screen.strip.height
                    radius: Math.min(width, height) / 2
                    color: flight.active ? tile.tokens.accent : tile.tokens.strip
                }
                // The selected text of a copy, away from the bar.
                Rectangle {
                    id: selected
                    x: tile.dock.side === Qt.RightEdge ? tile.tokens.spaceSection : parent.width - width - tile.tokens.spaceSection
                    y: tile.dock.side === Qt.BottomEdge ? tile.tokens.spaceSection + tile.dock.panelGap : parent.height - height - tile.tokens.spaceSection
                    width: words.implicitWidth
                    height: words.implicitHeight
                    visible: !tile.pastes
                    color: Qt.tint(tile.tokens.surface, Qt.alpha(tile.tokens.accent, 0.35))

                    Text {
                        id: words
                        textFormat: Text.PlainText
                        text: tile.example
                        color: tile.tokens.text
                        font.pixelSize: tile.tokens.fontHeading
                    }
                }

                Loader {
                    id: flight
                    objectName: "previewFlight"
                    anchors.fill: parent
                    active: false
                    sourceComponent: {
                        if (tile.pastes)
                            return tile.style === Settings.Card ? pastedCard : pastedLetters;
                        return tile.style === Settings.Card ? copiedCard : copiedLetters;
                    }
                }
                Connections {
                    target: flight.item
                    function onLanded() {
                        flight.active = false;
                    }
                }
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            textFormat: Text.PlainText
            text: tile.text
            color: tile.tokens.text
            font.pixelSize: tile.tokens.fontBody
            font.weight: tile.chosen ? Font.DemiBold : Font.Normal
        }
    }

    Component {
        id: copiedLetters
        CopyLetters {
            tokens: tile.tokens
            dock: tile.dock
            text: tile.example
            area: Qt.rect(selected.x, selected.y + selected.height / 2, selected.width, 0)
        }
    }
    Component {
        id: copiedCard
        CopyCard {
            tokens: tile.tokens
            dock: tile.dock
            text: tile.example
            area: Qt.rect(selected.x, selected.y, selected.width, selected.height)
        }
    }
    Component {
        id: pastedLetters
        FlyingLetters {
            tokens: tile.tokens
            letters: LetterPlaces.at(tile.example, Qt.point(screen.strip.x + screen.strip.width / 2, screen.strip.y + screen.strip.height / 2), tokens.mostLetters)
            to: Qt.point(screen.width / 2, screen.height / 2)
            upright: tile.dock.upright
        }
    }
    Component {
        id: pastedCard
        // The Loader would stretch the card itself.
        Item {
            id: paste
            signal landed

            PasteFlight {
                tokens: tile.tokens
                number: 1
                preview: ""
                from: screen.strip
                target: Qt.point(screen.width / 2, screen.height / 2)
                onLanded: paste.landed()
            }
        }
    }
}
