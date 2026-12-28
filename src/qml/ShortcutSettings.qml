pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// The keys that work everywhere, and copying by dragging.
SettingsSection {
    id: page

    required property Settings settings
    required property Shortcuts shortcuts

    readonly property string heldKeys: settings.modifiers.map(name => shortcuts.keyLabel(name)).join("+")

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
    RowLayout {
        Layout.fillWidth: true
        spacing: page.tokens.spaceLarge

        SettingsText {
            tokens: page.tokens
            Layout.fillWidth: true
            text: qsTr("Letter that opens the history")
        }
        SettingField {
            id: historyKey
            objectName: "historyKey"
            tokens: page.tokens
            implicitWidth: page.tokens.settingHeight + page.tokens.spaceMedium
            horizontalAlignment: TextInput.AlignHCenter
            text: page.settings.historyKey
            // Selected on focus, so typing a letter replaces the old one.
            maximumLength: 1
            validator: RegularExpressionValidator {
                regularExpression: /[A-Za-z]/
            }
            Accessible.name: qsTr("Letter that opens the history")
            onActiveFocusChanged: activeFocus ? selectAll() : text = page.settings.historyKey
            onTextEdited: {
                if (text === "")
                    return;
                page.settings.historyKey = text;
                text = page.settings.historyKey;
                selectAll();
            }
        }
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
        text: qsTr("History: %1. Paste: %2 to 9. Copy: hold %3 and drag over text.").arg(page.heldKeys + "+" + page.settings.historyKey).arg(page.heldKeys + "+1").arg(page.heldKeys)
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
