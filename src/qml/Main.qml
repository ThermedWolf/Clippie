pragma ComponentBehavior: Bound

import QtQuick

// The bar. The window keeps one size, large enough for the open grid, and only
// the panel inside it animates: resizing a Wayland surface every frame stutters.
OverlayWindow {
    id: window

    required property HistoryModel history
    required property BarController controller
    required property ClipboardMonitor clipboard
    required property Shortcuts shortcuts
    required property TextPaster paster
    required property Theme theme
    required property Settings settings
    required property Autostart autostart
    required property DeviceSync devices
    required property SharePicker sharePicker
    required property Firewall firewall
    required property Updater updater

    readonly property int mode: controller.mode
    readonly property bool sharing: mode === BarController.Share
    // A device that asks goes first, because its request expires.
    readonly property BarQuestion question: {
        if (devices.requestName !== "")
            return request;
        if (firewall.asking)
            return firewallQuestion;
        return updater.asking ? updateQuestion : request;
    }
    readonly property int targetWidth: {
        if (controller.browsing)
            return historyView.implicitWidth;
        if (sharing)
            return Math.min(width, shareView.implicitWidth);
        if (mode === BarController.Question)
            return Math.min(width, question.implicitWidth);
        return mode === BarController.Buttons ? Math.min(width, buttons.implicitWidth) : barDock.upright ? barDock.thickness : strip.length;
    }
    readonly property int targetHeight: {
        if (controller.browsing)
            return historyView.implicitHeight;
        if (sharing)
            return shareView.implicitHeight;
        if (mode === BarController.Question)
            return question.implicitHeight;
        return mode === BarController.Buttons ? buttons.implicitHeight : barDock.upright ? strip.length : barDock.thickness;
    }

    width: Math.min(designTokens.maxPanelWidth, keys.Screen.width > 0 ? keys.Screen.width - 32 : designTokens.maxPanelWidth)
    height: {
        const wanted = barDock.upright ? designTokens.uprightPanelHeight : designTokens.panelHeight;
        // Asked in both cases: on X11 a window gets another size when the scale of the screen changes.
        const screenHeight = keys.Screen.height;
        return screenHeight > 0 ? Math.min(wanted, screenHeight - 2 * designTokens.spaceSection) : wanted;
    }
    edge: barDock.side
    title: "Clippie"
    // Hovering alone leaves the keyboard with the app the user is typing in.
    // Once a copy is shared, the app gets it back while the answer still shows.
    grabsKeyboard: controller.browsing || controller.activeButton >= 0 || sharing && sharePicker.sentTo < 0
    inputArea: Qt.rect(barDock.placeX(width, targetWidth, 0), barDock.placeY(height, targetHeight, 0), targetWidth, targetHeight)
    // Shown only once it has its size: Wayland ends the app over a surface without one.
    Component.onCompleted: visible = true
    onKeyboardLost: if (!sharing || sharePicker.sentTo < 0)
        controller.close()

    Tokens {
        id: designTokens
        theme: window.theme
        customSurface: window.settings.barColor
        customAccent: window.settings.accentColor
        animated: window.settings.animateBar
    }
    Dock {
        id: barDock
        tokens: designTokens
        side: window.settings.barSide
    }

    Item {
        id: keys
        anchors.fill: parent
        focus: true

        Keys.onLeftPressed: window.sharing ? window.sharePicker.move(-1) : window.controller.moveLeft()
        Keys.onRightPressed: window.sharing ? window.sharePicker.move(1) : window.controller.moveRight()
        Keys.onUpPressed: window.sharing ? window.sharePicker.move(-1) : window.controller.moveUp()
        Keys.onDownPressed: window.sharing ? window.sharePicker.move(1) : window.controller.moveDown()
        Keys.onPressed: event => {
            // The digit of the copy may still be down, and must not pick a device as well.
            const digit = window.sharing && !event.isAutoRepeat ? window.shortcuts.digit(event.key, event.nativeScanCode) : 0;
            if (digit === 0)
                return;
            event.accepted = true;
            window.sharePicker.sendTo(digit - 1);
        }
        Keys.onEscapePressed: window.controller.close()
        Keys.onReturnPressed: event => choose(event.isAutoRepeat)
        Keys.onEnterPressed: event => choose(event.isAutoRepeat)

        function choose(repeated: bool): void {
            // Held a moment too long, Enter would also paste from the history it just
            // opened, or pause and resume over and over.
            if (repeated)
                return;
            if (window.mode === BarController.Buttons)
                buttons.pressActive();
            else if (window.sharing)
                window.sharePicker.sendToSelected();
            else
                window.controller.chooseSelected();
        }

        Rectangle {
            id: panel
            objectName: "panel"

            x: barDock.placeX(parent.width, width, 0)
            y: barDock.placeY(parent.height, height, 0)
            width: window.targetWidth
            height: window.targetHeight
            clip: true
            color: window.mode === BarController.Strip ? strip.color : designTokens.surface
            radius: window.mode === BarController.Strip ? barDock.thickness / 2 : designTokens.radiusPanel
            border.width: window.mode === BarController.Strip ? 0 : 1
            // Lit like the resting bar while a copy from another device slides into it.
            border.color: copyArrival.visible && copyArrival.besideHistory ? designTokens.accent : designTokens.border
            Accessible.role: Accessible.ToolBar
            Accessible.name: "Clippie"

            Behavior on width {
                NumberAnimation {
                    duration: designTokens.durationPanel
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on height {
                NumberAnimation {
                    duration: designTokens.durationPanel
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on radius {
                NumberAnimation {
                    duration: designTokens.durationPanel
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on color {
                ColorAnimation {
                    duration: designTokens.durationFast
                }
            }

            Behavior on border.color {
                ColorAnimation {
                    duration: designTokens.durationFast
                }
            }

            HoverHandler {
                onHoveredChanged: window.controller.setHovered(hovered)
            }

            CopyPulse {
                objectName: "copyPulse"
                tokens: designTokens
                dock: barDock
                visible: strip.copying && window.settings.animateCopy && window.mode === BarController.Strip
            }

            ButtonRow {
                id: buttons
                x: barDock.placeX(panel.width, width, 0)
                y: barDock.placeY(panel.height, height, 0)
                dock: barDock
                visible: opacity > 0
                opacity: window.mode === BarController.Buttons ? 1 : 0
                enabled: window.mode === BarController.Buttons
                tokens: designTokens
                history: window.history
                controller: window.controller
                clipboard: window.clipboard
                problem: window.history.problem || window.paster.problem || window.shortcuts.problem

                Behavior on opacity {
                    NumberAnimation {
                        duration: designTokens.durationFast
                    }
                }
            }

            DeviceRequest {
                id: request
                objectName: "deviceRequest"
                x: barDock.placeX(panel.width, width, 0)
                y: barDock.placeY(panel.height, height, 0)
                visible: opacity > 0
                opacity: window.mode === BarController.Question && window.question === this ? 1 : 0
                enabled: window.mode === BarController.Question && window.question === this
                tokens: designTokens
                devices: window.devices

                Behavior on opacity {
                    NumberAnimation {
                        duration: designTokens.durationFast
                    }
                }
            }

            FirewallQuestion {
                id: firewallQuestion
                objectName: "firewallQuestion"
                x: barDock.placeX(panel.width, width, 0)
                y: barDock.placeY(panel.height, height, 0)
                visible: opacity > 0
                opacity: window.mode === BarController.Question && window.question === this ? 1 : 0
                enabled: window.mode === BarController.Question && window.question === this && !firewall.working
                tokens: designTokens
                firewall: window.firewall

                Behavior on opacity {
                    NumberAnimation {
                        duration: designTokens.durationFast
                    }
                }
            }

            UpdateQuestion {
                id: updateQuestion
                objectName: "updateQuestion"
                x: barDock.placeX(panel.width, width, 0)
                y: barDock.placeY(panel.height, height, 0)
                visible: opacity > 0
                opacity: window.mode === BarController.Question && window.question === this ? 1 : 0
                enabled: window.mode === BarController.Question && window.question === this && updater.state !== Updater.Installing
                tokens: designTokens
                updater: window.updater

                Behavior on opacity {
                    NumberAnimation {
                        duration: designTokens.durationFast
                    }
                }
            }

            HistoryView {
                id: historyView
                x: barDock.placeX(panel.width, width, 0)
                y: barDock.placeY(panel.height, height, 0)
                room: Qt.size(window.width, window.height)
                dock: barDock
                visible: opacity > 0
                opacity: window.controller.browsing ? 1 : 0
                enabled: window.controller.browsing
                tokens: designTokens
                history: window.history
                controller: window.controller
                showsPrivateLength: window.settings.showPrivateLength

                Behavior on opacity {
                    NumberAnimation {
                        duration: designTokens.durationFast
                    }
                }
            }

            ShareView {
                id: shareView
                objectName: "shareView"
                x: barDock.placeX(panel.width, width, 0)
                y: barDock.placeY(panel.height, height, 0)
                room: Qt.size(window.width, window.height)
                visible: opacity > 0
                opacity: window.sharing ? 1 : 0
                enabled: window.sharing
                tokens: designTokens
                picker: window.sharePicker
                friends: window.devices.friends
                showsPrivateLength: window.settings.showPrivateLength

                Behavior on opacity {
                    NumberAnimation {
                        duration: designTokens.durationFast
                    }
                }
            }
        }

        // The resting bar stretches and lights up when a copy lands or is pasted; it dims while paused.
        // During a drag that copies, it dims for the moving light, or lights up itself without animations.
        QtObject {
            id: strip
            property bool flashing: false
            property bool copying: false
            // Lit from the moment the card leaves it until the card is back.
            // It also stays lit until it has eaten the last letter of a new copy.
            readonly property bool active: flashing || window.paster.busy || copyArrival.visible || copyFlight.visible
            readonly property int length: active || copying ? designTokens.stripActiveLength : designTokens.stripLength
            readonly property color color: {
                if (copying)
                    return window.settings.animateCopy ? designTokens.border : designTokens.accent;
                if (active)
                    return designTokens.accent;
                return window.clipboard.paused ? designTokens.stripPaused : designTokens.strip;
            }
        }
        Timer {
            id: flash
            interval: designTokens.durationFlash
            onTriggered: strip.flashing = false

            function show(): void {
                strip.flashing = true;
                restart();
            }
        }
        Connections {
            target: window.shortcuts
            function onDragMoved() {
                strip.copying = true;
            }
            function onDragEnded() {
                strip.copying = false;
            }
        }
        Timer {
            running: strip.copying
            interval: designTokens.durationLongestDrag
            onTriggered: strip.copying = false
        }
        Connections {
            target: window.history
            function onAdded() {
                flash.show();
            }
        }
        // Keeps the light on for a moment after pastes too quick to notice.
        Connections {
            target: window.paster
            function onBusyChanged() {
                flash.show();
            }
        }
        // A copy from another device is on the clipboard, which nothing else shows.
        Connections {
            target: window.devices
            function onCopyReceived(text, late, kind, barSide, accent, friendName) {
                // A late copy only went into the history. From a friend that is news as well.
                if (!late || friendName !== "")
                    showArrival(kind, barSide, accent, friendName);
            }
            function onLargeCopyArrived(kind, barSide, accent, friendName) {
                showArrival(kind, barSide, accent, friendName);
            }
            function onPrivateCopyReceived(text, kind, barSide, accent, friendName) {
                showArrival(kind, barSide, accent, friendName);
            }

            function showArrival(kind: int, barSide: int, accent: string, friendName: string): void {
                const browsing = window.controller.browsing;
                if (window.clipboard.paused || !browsing && window.mode !== BarController.Strip)
                    return;
                if (window.settings.animateCopy)
                    copyArrival.arrive(kind, barSide, accent, friendName, browsing);
                else
                    flash.show();
            }
        }
        Connections {
            target: window.clipboard
            function onSelectionCopied(text, area) {
                if (window.settings.animateCopy)
                    copyFlight.fly(text, area);
            }
        }
        Connections {
            target: window.controller
            function onSettingsRequested() {
                settingsLoader.active = true;
                window.bringForward(settingsLoader.item as SettingsWindow);
            }
        }

        // Only exists while it is open, so it costs no memory in the background.
        Loader {
            id: settingsLoader
            objectName: "settingsLoader"
            active: false
            sourceComponent: SettingsWindow {
                theme: window.theme
                settings: window.settings
                autostart: window.autostart
                shortcuts: window.shortcuts
                devices: window.devices
                firewall: window.firewall
                onClosing: Qt.callLater(() => settingsLoader.active = false)
            }
        }
    }

    CopyArrival {
        id: copyArrival
        objectName: "copyArrival"
        tokens: designTokens
        dock: barDock
        panelSize: Qt.size(panel.width, panel.height)
        // One size for both places: room for the open history with the card at its side.
        width: Math.min(keys.Screen.width, window.width + 2 * besideRoom)
        height: window.height
        onMerged: flash.show()
    }

    // The card belongs to what it came out of, which is gone now. Showing more or fewer
    // copies only changes the size of the history, and the card follows that.
    onModeChanged: {
        if (!(copyArrival.besideHistory && controller.browsing))
            copyArrival.cancel();
        if (controller.browsing || controller.activeButton >= 0 || mode === BarController.Share)
            keyHints.close();
    }

    CopyFlight {
        id: copyFlight
        objectName: "copyFlight"
        tokens: designTokens
        dock: barDock
        style: window.settings.copyStyle
    }

    KeyHints {
        id: keyHints
        objectName: "keyHints"
        tokens: designTokens
        dock: barDock
        history: window.history
        shortcuts: window.shortcuts
        barKey: window.settings.barKey
        historyKey: window.settings.historyKey
        shareKeys: window.devices.friends.count > 0 ? window.settings.shareModifiers.map(name => window.shortcuts.keyLabel(name)).join("+") : ""
        showsPrivateLength: window.settings.showPrivateLength
        pasteStyle: window.settings.pasteStyle
    }
    Connections {
        target: window.shortcuts
        function onKeysHeld(target) {
            // The open history already shows the copies, and the open bar is in use.
            if (window.settings.showHints && !window.grabsKeyboard)
                keyHints.open(target);
        }
        function onShareKeysHeld(target) {
            if (window.settings.showHints && !window.grabsKeyboard)
                keyHints.openToShare(target);
        }
        function onKeysReleased() {
            keyHints.close();
        }
        // Also when there is no copy with that number.
        function onShareRequested() {
            keyHints.close();
        }
        // Together with the paste itself, which main.cpp starts.
        function onPasteRequested(index, target) {
            if (index < window.history.count) {
                if (!keyHints.opened)
                    flash.show();
                if (window.settings.animatePaste)
                    keyHints.sendToWindow(index, target);
            }
            keyHints.close();
        }
    }

    // Clicking anywhere else closes the history, or the buttons once the keys are on them. It sits one layer below the bar.
    OverlayWindow {
        objectName: "clickAway"
        coversScreen: true
        width: keys.Screen.width
        height: keys.Screen.height
        visible: window.grabsKeyboard
        // Windows puts the newest window on top.
        onVisibleChanged: if (visible)
            window.raise()

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onPressed: window.controller.close()
        }
    }
}
