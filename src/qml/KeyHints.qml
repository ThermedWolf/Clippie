pragma ComponentBehavior: Bound

import QtQuick

// What the held shortcut keys can do: a pop-up with the latest copies and the
// number that pastes each, or with the keys for sharing, shares it. A paste also flies from here into the window. It
// covers the screen but lets every click through.
OverlayWindow {
    id: hints

    required property Tokens tokens
    required property Dock dock
    required property HistoryModel history
    required property Shortcuts shortcuts
    required property string barKey
    required property string historyKey
    // The keys that share a copy with 1 to 9, or empty when there is nobody to share with.
    required property string shareKeys
    required property bool showsPrivateLength
    // One of Settings.FlightStyle.
    required property int pasteStyle

    readonly property int cardsShown: 5
    readonly property int digits: 9
    // The keys are held, or a paste is still leaving its card.
    readonly property bool opened: held || leaving > 0
    property bool held: false
    // The numbers share a copy instead of pasting it.
    property bool sharing: false
    // How many pastes still have letters on their card.
    property int leaving: 0
    // { number, preview, isPrivate, privateLength, copiedAt, image, imageSize, fileCount, fileSize } for each copy in the pop-up.
    property var copies: []
    // The digits after those, as the user reads them: "6–9".
    property string olderDigits: ""
    property bool canOpenBar: false
    property bool canOpenHistory: false
    property bool canDrag: false
    property bool canShare: false

    // `target` is the window the user works in, on the desktop.
    function open(target: rect): void {
        show(target, false);
    }

    function openToShare(target: rect): void {
        show(target, true);
    }

    function show(target: rect, toShare: bool): void {
        // A paste is still landing on another screen.
        if (!moveToScreenOf(target))
            return;
        sharing = toShare;
        refresh();
        held = true;
    }

    function close(): void {
        held = false;
    }

    // The text flies from its card in the pop-up when that is open, and otherwise from
    // the bar, to the middle of `target`, the window it is pasted in.
    function sendToWindow(index: int, target: rect): void {
        if (target.width <= 0 || !moveToScreenOf(target))
            return;
        const number = index + 1;
        const place = opened ? copies.findIndex(copy => copy.number === number) : -1;
        const card = place >= 0 ? cards.itemAt(place) as HintCard : null;
        // The scene has no size yet when the window shows for the first time.
        const start = card ? scene.mapFromItem(card, 0, 0, card.width, card.height) : dock.litStrip(width, height);
        const middle = Qt.point(target.x + target.width / 2 - scene.Screen.virtualX, target.y + target.height / 2 - scene.Screen.virtualY);
        const copy = history.index(index, 0);
        // Nobody may read a private copy, an image has no letters, and of files the names are
        // not what is pasted, so those fly as a card.
        const fileCount = history.data(copy, HistoryModel.FileCountRole);
        const hasLetters = !history.data(copy, HistoryModel.IsPrivateRole) && history.data(copy, HistoryModel.ImageRole) === "" && fileCount === 0;
        if (pasteStyle === Settings.Letters && hasLetters) {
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
            image: card ? card.image : "",
            fileCount: card ? fileCount : 0,
            from: start,
            target: middle
        });
    }

    function refresh(): void {
        const shown = [];
        const older = [];
        for (let number = 1; number <= Math.min(digits, history.count); ++number) {
            if (shortcuts.isTaken(sharing ? shortcuts.shareName(number) : String(number)))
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
                copiedAt: history.data(copy, HistoryModel.CopiedAtRole),
                image: history.data(copy, HistoryModel.ImageRole),
                imageSize: history.data(copy, HistoryModel.ImageSizeRole),
                fileCount: history.data(copy, HistoryModel.FileCountRole),
                fileSize: history.data(copy, HistoryModel.FileSizeRole)
            });
        }
        copies = shown;
        olderDigits = older.length > 1 ? older[0] + "–" + older[older.length - 1] : older.join("");
        canOpenBar = !sharing && !shortcuts.isTaken(barKey);
        canOpenHistory = !sharing && !shortcuts.isTaken(historyKey);
        canDrag = !sharing && shortcuts.canDrag();
        canShare = !sharing && shareKeys !== "" && history.count > 0;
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
                            image: modelData.image
                            imageSize: modelData.imageSize
                            fileCount: modelData.fileCount
                            fileSize: modelData.fileSize
                            width: panel.cardWidth
                            height: panel.cardHeight
                        }
                    }
                }
                Text {
                    objectName: "hintsEmpty"
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: hints.history.count === 0
                    text: qsTr("Nothing saved yet. What you copy appears here.")
                    textFormat: Text.PlainText
                    color: hints.tokens.text
                    font.pixelSize: hints.tokens.fontBody
                    width: hints.dock.upright ? panel.cardWidth : implicitWidth
                    wrapMode: Text.WordWrap
                }
                Grid {
                    id: keyList
                    anchors.horizontalCenter: parent.horizontalCenter
                    columns: hints.dock.upright ? 1 : 5
                    columnSpacing: hints.tokens.spaceExtraLarge
                    rowSpacing: hints.tokens.spaceMedium

                    Text {
                        objectName: "hintSharing"
                        visible: hints.sharing && hints.copies.length > 0
                        text: qsTr("Press the number of the copy to share")
                        textFormat: Text.PlainText
                        color: hints.tokens.text
                        font.pixelSize: hints.tokens.fontBody
                        width: hints.dock.upright ? panel.cardWidth : implicitWidth
                        wrapMode: Text.WordWrap
                    }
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
                    KeyHint {
                        objectName: "hintShare"
                        visible: hints.canShare
                        key: hints.shareKeys + "+1–9"
                        action: qsTr("Share")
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
                required property var model

                objectName: "pasteFlight"
                image: model.image
                fileCount: model.fileCount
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
