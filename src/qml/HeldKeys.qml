pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// Which keys to hold for a shortcut: at least two of them.
ColumnLayout {
    id: picker

    required property Tokens tokens
    required property Shortcuts shortcuts
    required property string title
    // Named as in Settings, and in its order.
    required property list<string> held
    // These together already mean something else.
    property list<string> unavailable: []
    // In front of the names of the buttons in the tests.
    required property string prefix

    signal picked(modifiers: list<string>)

    function without(name: string): list<string> {
        return held.filter(other => other !== name);
    }

    function isUnavailable(modifiers: list<string>): bool {
        return modifiers.length === unavailable.length && modifiers.every(name => unavailable.includes(name));
    }

    Layout.fillWidth: true
    spacing: tokens.spaceMedium

    SettingsText {
        tokens: picker.tokens
        Layout.fillWidth: true
        text: picker.title
    }
    Flow {
        Layout.fillWidth: true
        spacing: picker.tokens.spaceMedium

        Repeater {
            model: ["SUPER", "CTRL", "ALT", "SHIFT"]
            delegate: ChoiceButton {
                required property string modelData
                readonly property list<string> next: chosen ? picker.without(modelData) : picker.held.concat(modelData)

                objectName: picker.prefix + modelData
                tokens: picker.tokens
                exclusive: false
                text: picker.shortcuts.keyLabel(modelData)
                chosen: picker.held.includes(modelData)
                enabled: next.length >= 2 && !picker.isUnavailable(next)
                onClicked: picker.picked(next)
            }
        }
    }
}
