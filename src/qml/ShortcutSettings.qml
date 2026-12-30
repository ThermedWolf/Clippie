pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// The keys that work everywhere, and copying by dragging.
SettingsSection {
    id: page

    required property Settings settings
    required property Shortcuts shortcuts

    readonly property string heldKeys: labelsOf(settings.modifiers)

    function labelsOf(modifiers: list<string>): string {
        return modifiers.map(name => shortcuts.keyLabel(name)).join("+");
    }

    function withHeldKeys(key: string): string {
        return heldKeys + "+" + shortcuts.keyLabel(key);
    }

    HeldKeys {
        tokens: page.tokens
        shortcuts: page.shortcuts
        title: qsTr("Keys to hold (at least two)")
        prefix: "modifier-"
        held: page.settings.modifiers
        onPicked: modifiers => page.settings.modifiers = modifiers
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
    HeldKeys {
        Layout.topMargin: page.tokens.spaceMedium
        tokens: page.tokens
        shortcuts: page.shortcuts
        title: qsTr("Keys to hold to share with a friend's device")
        prefix: "shareModifier-"
        held: page.settings.shareModifiers
        unavailable: page.settings.modifiers
        onPicked: modifiers => page.settings.shareModifiers = modifiers
    }
    SettingsText {
        objectName: "shareSummary"
        tokens: page.tokens
        Layout.fillWidth: true
        text: qsTr("%1+1 to 9 shares that copy, once you have added a friend's device. These keys cannot be the same as those above.").arg(page.labelsOf(page.settings.shareModifiers))
        color: page.tokens.textMuted
        font.pixelSize: page.tokens.fontMeta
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
