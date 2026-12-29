pragma ComponentBehavior: Bound

import QtQuick

// Every change here takes effect and is saved at once, so there is no save button.
Window {
    id: window

    required property Theme theme
    required property Settings settings
    required property Autostart autostart
    required property Shortcuts shortcuts
    required property DeviceSync devices
    required property Firewall firewall

    readonly property var tabs: [
        {
            name: "general",
            title: qsTr("General"),
            page: generalPage
        },
        {
            name: "devices",
            title: qsTr("Devices"),
            page: devicesPage
        },
        {
            name: "appearance",
            title: qsTr("Appearance"),
            page: appearancePage
        },
        {
            name: "shortcuts",
            title: qsTr("Shortcuts"),
            page: shortcutsPage
        }
    ]
    property int currentTab: 0
    readonly property bool devicesOpen: tabs[currentTab].name === "devices"
    // A problem stays until the next attempt, so it only counts until it was seen.
    property bool unseenDeviceProblem: false

    Connections {
        target: window.devices
        function onProblemChanged() {
            window.unseenDeviceProblem = window.devices.problem !== "" && !window.devicesOpen;
        }
    }

    function needsAttention(name: string): bool {
        if (name === "devices")
            return devices.confirming || unseenDeviceProblem;
        return name === "shortcuts" && shortcuts.problem !== "";
    }

    function openTab(index: int): void {
        if (index !== currentTab)
            tabLineUnder.leave(tabButtons.itemAt(index));
        currentTab = index;
        if (devicesOpen)
            unseenDeviceProblem = false;
        page.showTop();
    }

    // For the arrow keys, which go around at both ends.
    function stepTab(step: int): void {
        const next = (currentTab + step + tabs.length) % tabs.length;
        // Before the switch, because the open tab cannot leave the Tab order while it has focus.
        tabButtons.itemAt(next).forceActiveFocus(Qt.TabFocusReason);
        openTab(next);
    }

    width: 600
    height: 720
    minimumWidth: 380
    minimumHeight: 320
    // An ordinary window of its own, not an attachment to the bar.
    transientParent: null
    visible: true
    title: qsTr("Clippie settings")
    color: designTokens.surface

    // Keeps the theme's background, so an unlucky bar color can always be undone here.
    Tokens {
        id: designTokens
        theme: window.theme
        customAccent: window.settings.accentColor
        animated: window.settings.animateBar
    }

    Component {
        id: generalPage
        GeneralSettings {
            tokens: designTokens
            settings: window.settings
            autostart: window.autostart
        }
    }
    Component {
        id: devicesPage
        DevicesSection {
            tokens: designTokens
            settings: window.settings
            devices: window.devices
            firewall: window.firewall
        }
    }
    Component {
        id: appearancePage
        AppearanceSettings {
            tokens: designTokens
            settings: window.settings
        }
    }
    Component {
        id: shortcutsPage
        ShortcutSettings {
            tokens: designTokens
            settings: window.settings
            shortcuts: window.shortcuts
        }
    }

    Item {
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: window.close()

        // Wraps in a narrow window, so every tab stays in view.
        Flow {
            id: tabRow
            // The names line up with the settings below them.
            x: content.x - designTokens.spaceLarge
            y: designTokens.spaceMedium
            width: content.width + 2 * designTokens.spaceLarge
            Accessible.role: Accessible.PageTabList
            Accessible.name: window.title
            Keys.onLeftPressed: window.stepTab(-1)
            Keys.onRightPressed: window.stepTab(1)

            Repeater {
                id: tabButtons
                model: window.tabs
                delegate: SettingsTab {
                    required property var modelData
                    required property int index

                    objectName: "tab-" + modelData.name
                    tokens: designTokens
                    text: modelData.title
                    current: window.currentTab === index
                    needsAttention: window.needsAttention(modelData.name)
                    onClicked: window.openTab(index)
                }
            }
        }
        SlidingLine {
            id: tabLineUnder
            objectName: "slidingLine"
            // The tabs exist only after the first pass of the Repeater.
            readonly property SettingsTab openTab: tabButtons.count > 0 ? tabButtons.itemAt(window.currentTab) as SettingsTab : null
            visible: openTab !== null
            tokens: designTokens
            target: openTab ?? tabRow
            targetWidth: openTab?.labelWidth ?? 0
            transform: Translate {
                x: tabRow.x
                y: tabRow.y
            }
        }
        Rectangle {
            id: tabLine
            anchors.top: tabRow.bottom
            width: parent.width
            height: 1
            color: designTokens.border
        }

        Flickable {
            id: page
            objectName: "settingsPage"
            anchors.top: tabLine.bottom
            anchors.bottom: parent.bottom
            width: parent.width
            clip: true
            contentWidth: width
            contentHeight: content.height + 2 * designTokens.spaceSection
            boundsBehavior: Flickable.StopAtBounds

            // A page moves this far for one step of the wheel in a browser, too. Qt's own
            // scrolling is shorter and drops part of a quick turn.
            function scrollBy(distance: real): void {
                const from = glide.running ? glide.to : contentY;
                glide.stop();
                glide.to = Math.max(0, Math.min(contentHeight - height, from + distance));
                glide.start();
            }
            function showTop(): void {
                glide.stop();
                contentY = 0;
            }
            NumberAnimation {
                id: glide
                target: page
                property: "contentY"
                duration: designTokens.durationFast
                easing.type: Easing.OutCubic
            }
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: event => page.scrollBy(-event.angleDelta.y)
            }
            onMovementStarted: glide.stop()

            function isOnPage(item: Item): bool {
                for (let parent = item; parent; parent = parent.parent)
                    if (parent === content)
                        return true;
                return false;
            }

            // Tabbing to a control below the edge brings it into view.
            function reveal(item: Item): void {
                if (!isOnPage(item))
                    return;
                glide.stop();
                const top = item.mapToItem(contentItem, 0, 0).y;
                if (top < contentY)
                    contentY = Math.max(0, top - designTokens.spaceExtraLarge);
                else if (top + item.height > contentY + height)
                    contentY = Math.min(contentHeight - height, top + item.height + designTokens.spaceExtraLarge - height);
            }
            Connections {
                target: window
                function onActiveFocusItemChanged() {
                    page.reveal(window.activeFocusItem);
                }
            }

            // Only the open page exists. Going to the devices therefore searches for them again.
            Loader {
                id: content
                // A tiled window can be very wide; a switch should stay near its label.
                x: (page.width - width) / 2
                y: designTokens.spaceSection
                width: Math.min(designTokens.maxSettingsWidth, page.width - 2 * designTokens.spaceSection)
                sourceComponent: window.tabs[window.currentTab].page
            }
        }
    }
}
