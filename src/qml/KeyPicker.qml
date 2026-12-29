pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// One key of a shortcut. The button shows it, and opens a pop-up that takes the next
// key pressed. A text field would not do: many keys type nothing.
RowLayout {
    id: picker

    required property Tokens tokens
    required property Shortcuts shortcuts
    required property string text
    // Named as in ShortcutKeys.
    required property string key
    // The key next to it, which cannot be chosen here too, and what to say then.
    required property string otherKey
    required property string otherKeyProblem
    // What the pop-up says: which keys to hold with it, and how to keep the old one.
    required property string hint
    signal picked(string name)

    Layout.fillWidth: true
    spacing: tokens.spaceLarge

    SettingsText {
        tokens: picker.tokens
        Layout.fillWidth: true
        text: picker.text
    }
    ChoiceButton {
        objectName: "keyButton"
        tokens: picker.tokens
        implicitHeight: picker.tokens.settingHeight
        text: picker.shortcuts.keyLabel(picker.key)
        Accessible.role: Accessible.Button
        Accessible.checkable: false
        Accessible.name: picker.text + ": " + text
        onClicked: popup.open()

        T.Popup {
            id: popup

            property string problem: ""

            function take(event: var): void {
                // Everything stays here: Tab and Esc would otherwise leave the pop-up or the window.
                event.accepted = true;
                const modifiers = [Qt.Key_Control, Qt.Key_Shift, Qt.Key_Alt, Qt.Key_AltGr, Qt.Key_Meta, Qt.Key_Super_L, Qt.Key_Super_R];
                if (event.isAutoRepeat || modifiers.includes(event.key))
                    return;
                if (event.key === Qt.Key_Escape) {
                    close();
                    return;
                }
                const onNumberPad = event.modifiers & Qt.KeypadModifier;
                const name = onNumberPad ? "" : picker.shortcuts.keyName(event.key);
                if (!onNumberPad && event.key >= Qt.Key_1 && event.key <= Qt.Key_9)
                    problem = qsTr("⚠ 1 to 9 already paste your copies.");
                else if (name === "")
                    problem = qsTr("⚠ This key cannot be used. Try a letter or an arrow key.");
                else if (name === picker.otherKey)
                    problem = picker.otherKeyProblem;
                else {
                    picker.picked(name);
                    close();
                }
            }

            parent: T.Overlay.overlay
            anchors.centerIn: parent
            width: Math.min(picker.tokens.dialogWidth, (parent?.width ?? 0) - 2 * picker.tokens.spaceExtraLarge)
            implicitHeight: contentHeight + topPadding + bottomPadding
            padding: picker.tokens.spaceExtraLarge
            modal: true
            focus: true
            closePolicy: T.Popup.CloseOnPressOutside
            onAboutToShow: problem = ""

            T.Overlay.modal: Rectangle {
                color: picker.tokens.scrim
            }
            background: Rectangle {
                radius: picker.tokens.radiusPanel
                color: picker.tokens.surface
                border.width: 1
                border.color: picker.tokens.border
            }
            contentItem: FocusScope {
                objectName: "keyCatcher"
                focus: true
                implicitHeight: message.implicitHeight
                Accessible.role: Accessible.Dialog
                Accessible.name: picker.text
                Accessible.description: picker.hint
                Keys.onPressed: event => popup.take(event)

                ColumnLayout {
                    id: message
                    width: parent.width
                    spacing: picker.tokens.spaceMedium

                    SettingsText {
                        tokens: picker.tokens
                        Layout.fillWidth: true
                        text: qsTr("Press any key")
                        font.pixelSize: picker.tokens.fontHeading
                        font.weight: Font.DemiBold
                        Accessible.role: Accessible.Heading
                        Accessible.name: text
                    }
                    SettingsText {
                        tokens: picker.tokens
                        Layout.fillWidth: true
                        text: picker.hint
                        color: picker.tokens.textMuted
                    }
                    SettingsText {
                        objectName: "keyProblem"
                        tokens: picker.tokens
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: popup.problem
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                    }
                    ChoiceButton {
                        objectName: "keyCancel"
                        tokens: picker.tokens
                        Layout.alignment: Qt.AlignRight
                        Layout.topMargin: picker.tokens.spaceMedium
                        // With the focus here, Space would press it instead of being picked.
                        focusPolicy: Qt.NoFocus
                        text: qsTr("Cancel")
                        Accessible.role: Accessible.Button
                        Accessible.checkable: false
                        onClicked: popup.close()
                    }
                }
            }
        }
    }
}
