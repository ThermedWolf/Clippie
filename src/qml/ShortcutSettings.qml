pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// The keys that work everywhere, and copying by dragging.
SettingsSection {
    id: page

    required property Settings settings
    required property Shortcuts shortcuts

    readonly property string heldKeys: settings.modifiers.map(name => shortcuts.keyLabel(name)).join("+")

    function withHeldKeys(key: string): string {
        return heldKeys + "+" + shortcuts.keyLabel(key);
    }

    function toggleModifier(name: string): void {
        const held = settings.modifiers;
        settings.modifiers = held.includes(name) ? held.filter(other => other !== name) : held.concat(name);
    }

    SettingsText {
        tokens: page.tokens
        text: qsTr("Keys to hold (at least two)")
    }
    Flow {
        Layout.fillWidth: true
        spacing: page.tokens.spaceMedium

        Repeater {
            model: ["SUPER", "CTRL", "ALT", "SHIFT"]
            delegate: ChoiceButton {
                required property string modelData

                objectName: "modifier-" + modelData
                tokens: page.tokens
                exclusive: false
                text: page.shortcuts.keyLabel(modelData)
                chosen: page.settings.modifiers.includes(modelData)
                enabled: !chosen || page.settings.modifiers.length > 2
                onClicked: page.toggleModifier(modelData)
            }
        }
    }
    KeyPicker {
        objectName: "barKey"
        tokens: page.tokens
        shortcuts: page.shortcuts
        text: qsTr("Key that opens the bar")
        key: page.settings.barKey
        otherKey: page.settings.historyKey
        otherKeyProblem: qsTr("⚠ This key already opens the history.")
        hint: qsTr("It opens the bar while you hold %1. Esc keeps the current key.").arg(page.heldKeys)
        onPicked: name => page.settings.barKey = name
    }
    KeyPicker {
        objectName: "historyKey"
        tokens: page.tokens
        shortcuts: page.shortcuts
        text: qsTr("Key that opens the history")
        key: page.settings.historyKey
        otherKey: page.settings.barKey
        otherKeyProblem: qsTr("⚠ This key already opens the bar.")
        hint: qsTr("It opens the history while you hold %1. Esc keeps the current key.").arg(page.heldKeys)
        onPicked: name => page.settings.historyKey = name
    }
    SettingSwitch {
        objectName: "showHintsSwitch"
        tokens: page.tokens
        text: qsTr("Show my latest copies while I hold the keys")
        checked: page.settings.showHints
        onToggled: page.settings.showHints = checked
    }
    SettingSwitch {
        objectName: "copyEveryDragSwitch"
        tokens: page.tokens
        text: qsTr("Always copy text I drag over")
        checked: page.settings.copyEveryDrag
        onToggled: page.settings.copyEveryDrag = checked
    }
    SettingsText {
        tokens: page.tokens
        Layout.fillWidth: true
        text: qsTr("Works without holding keys. Each selection then replaces what is on your clipboard, and goes to your history and your devices like any other copy.")
        color: page.tokens.textMuted
        font.pixelSize: page.tokens.fontMeta
    }
    SettingsText {
        objectName: "shortcutSummary"
        tokens: page.tokens
        Layout.fillWidth: true
        text: qsTr("Bar: %1. History: %2. Paste: %3 to 9. Copy: hold %4 and drag over text.").arg(page.withHeldKeys(page.settings.barKey)).arg(page.withHeldKeys(page.settings.historyKey)).arg(page.withHeldKeys("1")).arg(page.heldKeys)
        color: page.tokens.textMuted
        font.pixelSize: page.tokens.fontMeta
    }
    SettingsText {
        objectName: "shortcutProblem"
        tokens: page.tokens
        Layout.fillWidth: true
        visible: page.shortcuts.problem !== ""
        text: "⚠ " + page.shortcuts.problem
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }
}
