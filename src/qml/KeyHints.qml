pragma ComponentBehavior: Bound

import QtQuick

// What the held shortcut keys can do: a pop-up with the latest copies and the
// number that pastes each. A paste also flies from here into the window. It
// covers the screen but lets every click through.
OverlayWindow {
    id: hints

    required property Tokens tokens
    required property Dock dock
    required property HistoryModel history
    required property Shortcuts shortcuts
    required property string barKey
    required property string historyKey
    required property bool showsPrivateLength
    // One of Settings.FlightStyle.
    required property int pasteStyle

    readonly property int cardsShown: 5
    readonly property int digits: 9
    // The keys are held, or a paste is still leaving its card.
    readonly property bool opened: held || leaving > 0
    property bool held: false
    // How many pastes still have letters on their card.
    property int leaving: 0
    // The numbers of the copies to paste once the keys are let go, and where to.
    property var picked: []
    property rect target
    // { number, preview, isPrivate, privateLength, copiedAt } for each copy in the pop-up.
    property var copies: []
    // The digits after those, as the user reads them: "6–9".
    property string olderDigits: ""
    property bool canOpenBar: false
    property bool canOpenHistory: false
    property bool canDrag: false

    // `target` is the window the user works in, on the desktop.
    function open(target: rect): void {
        // A paste is still landing on another screen.
        if (!moveToScreenOf(target))
            return;
        refresh();
        held = true;
    }

    function close(): void {
        held = false;
        picked = [];
    }

    function pick(index: int, window: rect): void {
        picked = picked.concat(index + 1);
        target = window;
    }

    // The pop-up stays for the others that were picked with the same keys.
    function finishPick(index: int): void {
        const place = picked.indexOf(index + 1);
        picked = picked.filter((number, i) => i !== place);
        if (picked.length === 0)
            close();
    }

    // The paste happens now. Its text flies from its card in the pop-up when that is open,
    // and otherwise from the bar, to the middle of the window that was picked for.
    function sendToWindow(index: int): void {
        if (target.width <= 0 || !moveToScreenOf(target))
            return;
        const number = index + 1;
        const place = opened ? copies.findIndex(copy => copy.number === number) : -1;
        const card = place >= 0 ? cards.itemAt(place) as HintCard : null;
        // The scene has no size yet when the window shows for the first time.
        const start = card ? scene.mapFromItem(card, 0, 0, card.width, card.height) : dock.litStrip(width, height);
        const middle = Qt.point(target.x + target.width / 2 - scene.Screen.virtualX, target.y + target.height / 2 - scene.Screen.virtualY);
        const copy = history.index(index, 0);
        // Nobody may read a private copy, so it always flies as a card.
        if (pasteStyle === Settings.Letters && !history.data(copy, HistoryModel.IsPrivateRole)) {
            const area = card ? scene.mapFromItem(card, card.textArea) : Qt.rect(start.x + start.width / 2, start.y + start.height / 2, 0, 0);
            if (card)
                ++leaving;
            letterFlights.append({
                text: card ? card.shownText : history.data(copy, HistoryModel.PreviewRole),
                area: area,
                rowHeight: card ? card.rowHeight : 0,
                to: middle
            });
            return;
        }
        if (card)
            card.opacity = 0; // It is the one that flies now.
        flights.append({
            number: number,
            preview: card ? card.preview : "",
            from: start,
            target: middle
        });
    }

    function refresh(): void {
        const shown = [];
        const older = [];
        for (let number = 1; number <= Math.min(digits, history.count); ++number) {
            if (shortcuts.isTaken(String(number)))
                continue;
            if (number > cardsShown) {
                older.push(number);
                continue;
            }
            const copy = history.index(number - 1, 0);
            shown.push({
                number: number,
                preview: history.data(copy, HistoryModel.PreviewRole),
                isPrivate: history.data(copy, HistoryModel.IsPrivateRole),
                privateLength: history.data(copy, HistoryModel.PrivateLengthRole),
                copiedAt: history.data(copy, HistoryModel.CopiedAtRole)
            });
        }
        copies = shown;
        olderDigits = older.length > 1 ? older[0] + "–" + older[older.length - 1] : older.join("");
        canOpenBar = !shortcuts.isTaken(barKey);
        canOpenHistory = !shortcuts.isTaken(historyKey);
        canDrag = shortcuts.canDrag();
    }

    title: "Clippie keys"
    coversScreen: true
    ignoresPointer: true
    aboveFullscreen: true
    width: scene.Screen.width
    height: scene.Screen.height
    visible: opened || panel.opacity > 0 || flights.count > 0 || letterFlights.count > 0
    // No copied text stays in memory for a pop-up nobody sees.
    onVisibleChanged: if (!visible)
        copies = []

    // The keys can go up without Clippie hearing of it, for example on the lock screen.
    Timer {
        running: hints.picked.length > 0
        interval: hints.tokens.durationLongestPick
        onTriggered: hints.close()
    }
    Connections {
        target: hints.history
        enabled: hints.opened
        function onModelReset() {
            hints.refresh();
        }
    }

    Item {
        id: scene
        anchors.fill: parent

        Rectangle {
            id: panel
            objectName: "hintsPanel"

            readonly property int cardWidth: hints.dock.upright ? hints.tokens.uprightCardWidth : Math.floor((Math.min(hints.tokens.maxPanelWidth, scene.width - 2 * hints.tokens.spaceExtraLarge) - 2 * hints.tokens.spaceLarge + hints.tokens.spaceMedium) / hints.cardsShown) - hints.tokens.spaceMedium

            // Below each other they may not fit a small screen at full height.
            readonly property int cardHeight: {
                if (!hints.dock.upright)
                    return hints.tokens.cardHeight;
                const room = scene.height - 2 * hints.tokens.spaceSection - keyList.height - 3 * hints.tokens.spaceLarge;
                return Math.min(hints.tokens.cardHeight, Math.floor((room + hints.tokens.spaceMedium) / hints.cardsShown) - hints.tokens.spaceMedium);
            }
            // It slides a little way out of the bar.
            property real gap: hints.dock.panelGap + hints.tokens.spaceSection - (hints.opened ? 0 : hints.tokens.spaceMedium)

            x: hints.dock.placeX(scene.width, width, gap)
            y: hints.dock.placeY(scene.height, height, gap)
            width: content.width + 2 * hints.tokens.spaceLarge
            height: content.height + 2 * hints.tokens.spaceLarge
            opacity: hints.opened ? 1 : 0
            radius: hints.tokens.radiusPanel
            color: hints.tokens.surface
            border.width: 1
            border.color: hints.tokens.border
            Accessible.role: Accessible.ToolTip
            Accessible.name: "Clippie"

            Behavior on opacity {
                NumberAnimation {
                    duration: hints.opened ? hints.tokens.durationPanel : hints.tokens.durationFast
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on gap {
                NumberAnimation {
                    duration: hints.opened ? hints.tokens.durationPanel : hints.tokens.durationFast
                    easing.type: Easing.OutCubic
                }
            }

            Column {
                id: content
                x: hints.tokens.spaceLarge
                y: hints.tokens.spaceLarge
                spacing: hints.tokens.spaceLarge

                Grid {
                    anchors.horizontalCenter: parent.horizontalCenter
                    columns: hints.dock.upright ? 1 : hints.cardsShown
                    spacing: hints.tokens.spaceMedium
                    visible: hints.copies.length > 0

                    Repeater {
                        id: cards
                        model: hints.copies

                        delegate: HintCard {
                            required property var modelData

                            objectName: "hint-" + number
                            tokens: hints.tokens
                            number: modelData.number
                            preview: modelData.preview
                            isPrivate: modelData.isPrivate
                            privateLength: hints.showsPrivateLength ? modelData.privateLength : 0
                            copiedAt: modelData.copiedAt
                            width: panel.cardWidth
                            height: panel.cardHeight
                            // Letting go of the keys pastes this one.
                            border.width: hints.picked.includes(number) ? 2 : 1
                            border.color: hints.picked.includes(number) ? hints.tokens.accent : hints.tokens.border
                        }
                    }
                }
                Text {
                    objectName: "hintsEmpty"
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: hints.history.count === 0
                    text: qsTr("Nothing saved yet. Copy some text and it appears here.")
                    textFormat: Text.PlainText
                    color: hints.tokens.text
                    font.pixelSize: hints.tokens.fontBody
                    width: hints.dock.upright ? panel.cardWidth : implicitWidth
                    wrapMode: Text.WordWrap
                }
                Grid {
                    id: keyList
                    anchors.horizontalCenter: parent.horizontalCenter
                    columns: hints.dock.upright ? 1 : 4
                    columnSpacing: hints.tokens.spaceExtraLarge
                    rowSpacing: hints.tokens.spaceMedium

                    KeyHint {
                        objectName: "hintOlder"
                        visible: hints.olderDigits !== ""
                        key: hints.olderDigits
                        action: qsTr("Older copies")
                    }
                    KeyHint {
                        objectName: "hintBar"
                        visible: hints.canOpenBar
                        key: hints.shortcuts.keyLabel(hints.barKey)
                        action: qsTr("Bar")
                    }
                    KeyHint {
                        objectName: "hintHistory"
                        visible: hints.canOpenHistory
                        key: hints.shortcuts.keyLabel(hints.historyKey)
                        action: qsTr("History")
                    }
                    KeyHint {
                        objectName: "hintDrag"
                        visible: hints.canDrag
                        key: qsTr("Drag")
                        action: qsTr("Copy text")
                    }
                }
            }
        }

        ListModel {
            id: flights
            dynamicRoles: true
        }
        Repeater {
            model: flights

            delegate: PasteFlight {
                objectName: "pasteFlight"
                tokens: hints.tokens
                // They all take equally long, so the first one always lands first.
                onLanded: Qt.callLater(() => flights.remove(0))
            }
        }
        ListModel {
            id: letterFlights
            dynamicRoles: true
        }
        Repeater {
            model: letterFlights

            delegate: FlyingLetters {
                required property int index
                required property string text
                required property rect area
                // 0 for one that leaves from the bar, all from the same place.
                required property real rowHeight

                objectName: "pasteLetters"
                tokens: hints.tokens
                letters: rowHeight > 0 ? LetterPlaces.over(text, area, tokens.mostLetters, rowHeight) : LetterPlaces.at(text, Qt.point(area.x, area.y), tokens.mostLetters)
                // The pop-up stays until then, or the rest would come out of nowhere.
                onDeparted: if (rowHeight > 0)
                    --hints.leaving
                // A short text can overtake a long one, so it looks up its own place.
                onLanded: Qt.callLater(() => letterFlights.remove(index))
            }
        }
    }

    component KeyHint: Row {
        property alias key: cap.text
        property alias action: label.text

        spacing: hints.tokens.spaceMedium

        KeyCap {
            id: cap
            tokens: hints.tokens
        }
        Text {
            id: label
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            color: hints.tokens.textMuted
            font.pixelSize: hints.tokens.fontBody
        }
    }
}
