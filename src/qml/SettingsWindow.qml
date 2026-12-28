pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// Every change here takes effect and is saved at once, so there is no save button.
Window {
    id: window

    required property Theme theme
    required property Settings settings
    required property Autostart autostart
    required property Shortcuts shortcuts
    required property DeviceSync devices
    required property Firewall firewall

    readonly property string heldKeys: settings.modifiers.map(name => shortcuts.keyLabel(name)).join("+")

    function toggleModifier(name: string): void {
        const held = settings.modifiers;
        settings.modifiers = held.includes(name) ? held.filter(other => other !== name) : held.concat(name);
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

    Flickable {
        id: page
        objectName: "settingsPage"
        anchors.fill: parent
        contentWidth: width
        contentHeight: content.implicitHeight + 2 * designTokens.spaceSection
        boundsBehavior: Flickable.StopAtBounds
        focus: true
        Keys.onEscapePressed: window.close()

        // A page moves this far for one step of the wheel in a browser, too. Qt's own
        // scrolling is shorter and drops part of a quick turn.
        function scrollBy(distance: real): void {
            const from = glide.running ? glide.to : contentY;
            glide.stop();
            glide.to = Math.max(0, Math.min(contentHeight - height, from + distance));
            glide.start();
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

        // Tabbing to a control below the edge brings it into view.
        function reveal(item: Item): void {
            if (!item || !content.contains(item.mapToItem(content, 0, 0)))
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
                if (window.activeFocusItem && window.activeFocusItem !== page)
                    page.reveal(window.activeFocusItem);
            }
        }

        ColumnLayout {
            id: content
            // A tiled window can be very wide; a switch should stay near its label.
            x: (page.width - width) / 2
            y: designTokens.spaceSection
            width: Math.min(designTokens.maxSettingsWidth, page.width - 2 * designTokens.spaceSection)
            spacing: designTokens.spaceSection

            SettingsSection {
                tokens: designTokens
                title: qsTr("General")

                SettingsText {
                    tokens: designTokens
                    text: qsTr("Language")
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: designTokens.spaceMedium

                    Repeater {
                        model: [
                            {
                                code: "",
                                name: qsTr("Same as system")
                            },
                            {
                                code: "nl",
                                name: "Nederlands"
                            },
                            {
                                code: "en",
                                name: "English"
                            }
                        ]
                        delegate: ChoiceButton {
                            required property var modelData

                            objectName: "language-" + modelData.code
                            tokens: designTokens
                            text: modelData.name
                            chosen: window.settings.language === modelData.code
                            onClicked: window.settings.language = modelData.code
                        }
                    }
                }
                SettingSwitch {
                    objectName: "autostartSwitch"
                    tokens: designTokens
                    enabled: window.autostart.available
                    text: qsTr("Start when I log in")
                    checked: window.autostart.enabled
                    onToggled: window.autostart.enabled = checked
                }
                SettingsText {
                    tokens: designTokens
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: {
                        if (!window.autostart.available)
                            return qsTr("Available once Clippie is installed.");
                        return window.autostart.failed ? qsTr("⚠ This could not be changed. Check your system's settings for startup apps.") : "";
                    }
                    font.pixelSize: designTokens.fontMeta
                    color: designTokens.textMuted
                }
            }

            DevicesSection {
                tokens: designTokens
                settings: window.settings
                devices: window.devices
                firewall: window.firewall
            }

            SettingsSection {
                tokens: designTokens
                title: qsTr("Colors")

                ColorChoice {
                    objectName: "barColor"
                    tokens: designTokens
                    label: qsTr("Bar")
                    value: window.settings.barColor
                    presets: [
                        {
                            name: qsTr("Charcoal"),
                            color: "#1F2430"
                        },
                        {
                            name: qsTr("Navy"),
                            color: "#14284B"
                        },
                        {
                            name: qsTr("Forest"),
                            color: "#1B3A2F"
                        },
                        {
                            name: qsTr("Plum"),
                            color: "#43233F"
                        },
                        {
                            name: qsTr("White"),
                            color: "#FFFFFF"
                        }
                    ]
                    onPicked: color => window.settings.barColor = color
                }
                ColorChoice {
                    objectName: "accentColor"
                    tokens: designTokens
                    label: qsTr("Highlights")
                    value: window.settings.accentColor
                    presets: [
                        {
                            name: qsTr("Blue"),
                            color: "#4C8DFF"
                        },
                        {
                            name: qsTr("Green"),
                            color: "#3FB97F"
                        },
                        {
                            name: qsTr("Yellow"),
                            color: "#F2C230"
                        },
                        {
                            name: qsTr("Orange"),
                            color: "#F08A3C"
                        },
                        {
                            name: qsTr("Pink"),
                            color: "#E85D9E"
                        }
                    ]
                    onPicked: color => window.settings.accentColor = color
                }
            }

            SettingsSection {
                tokens: designTokens
                title: qsTr("Animations")

                SettingSwitch {
                    objectName: "animateBarSwitch"
                    tokens: designTokens
                    text: qsTr("Slide the bar open and closed")
                    checked: window.settings.animateBar
                    onToggled: window.settings.animateBar = checked
                }
                SettingSwitch {
                    objectName: "animateCopySwitch"
                    tokens: designTokens
                    text: qsTr("Fly dragged copies into the bar")
                    checked: window.settings.animateCopy
                    onToggled: window.settings.animateCopy = checked
                }
                SettingSwitch {
                    objectName: "animateTypingSwitch"
                    tokens: designTokens
                    text: qsTr("Type short pastes letter by letter")
                    checked: window.settings.animateTyping
                    onToggled: window.settings.animateTyping = checked
                }
            }

            SettingsSection {
                tokens: designTokens
                title: qsTr("Shortcuts")

                SettingsText {
                    tokens: designTokens
                    text: qsTr("Keys to hold (at least two)")
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: designTokens.spaceMedium

                    Repeater {
                        model: ["SUPER", "CTRL", "ALT", "SHIFT"]
                        delegate: ChoiceButton {
                            required property string modelData

                            objectName: "modifier-" + modelData
                            tokens: designTokens
                            exclusive: false
                            text: window.shortcuts.keyLabel(modelData)
                            chosen: window.settings.modifiers.includes(modelData)
                            enabled: !chosen || window.settings.modifiers.length > 2
                            onClicked: window.toggleModifier(modelData)
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: designTokens.spaceLarge

                    SettingsText {
                        tokens: designTokens
                        Layout.fillWidth: true
                        text: qsTr("Letter that opens the history")
                    }
                    SettingField {
                        id: historyKey
                        objectName: "historyKey"
                        tokens: designTokens
                        implicitWidth: designTokens.settingHeight + designTokens.spaceMedium
                        horizontalAlignment: TextInput.AlignHCenter
                        text: window.settings.historyKey
                        // Selected on focus, so typing a letter replaces the old one.
                        maximumLength: 1
                        validator: RegularExpressionValidator {
                            regularExpression: /[A-Za-z]/
                        }
                        Accessible.name: qsTr("Letter that opens the history")
                        onActiveFocusChanged: activeFocus ? selectAll() : text = window.settings.historyKey
                        onTextEdited: {
                            if (text === "")
                                return;
                            window.settings.historyKey = text;
                            text = window.settings.historyKey;
                            selectAll();
                        }
                    }
                }
                SettingSwitch {
                    objectName: "copyEveryDragSwitch"
                    tokens: designTokens
                    text: qsTr("Always copy text I drag over")
                    checked: window.settings.copyEveryDrag
                    onToggled: window.settings.copyEveryDrag = checked
                }
                SettingsText {
                    tokens: designTokens
                    Layout.fillWidth: true
                    text: qsTr("Works without holding keys. Each selection then replaces what is on your clipboard, and goes to your history and your devices like any other copy.")
                    color: designTokens.textMuted
                    font.pixelSize: designTokens.fontMeta
                }
                SettingsText {
                    objectName: "shortcutSummary"
                    tokens: designTokens
                    Layout.fillWidth: true
                    text: qsTr("History: %1. Paste: %2 to 9. Copy: hold %3 and drag over text.").arg(window.heldKeys + "+" + window.settings.historyKey).arg(window.heldKeys + "+1").arg(window.heldKeys)
                    color: designTokens.textMuted
                    font.pixelSize: designTokens.fontMeta
                }
                SettingsText {
                    objectName: "shortcutProblem"
                    tokens: designTokens
                    Layout.fillWidth: true
                    visible: window.shortcuts.problem !== ""
                    text: "⚠ " + window.shortcuts.problem
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: text
                }
            }
        }
    }
}
