import QtQuick
import QtQuick.Layouts

// Picks a color: the theme's, a ready-made one, or any "#RRGGBB".
ColumnLayout {
    id: picker

    required property Tokens tokens
    required property string label
    // "#RRGGBB", or empty for the theme's color.
    required property string value
    // A list of {name, color}.
    required property var presets

    signal picked(string color)

    function isColor(text: string): bool {
        return /^#[0-9a-f]{6}$/i.test(text);
    }

    Layout.fillWidth: true
    spacing: tokens.spaceSmall

    SettingsText {
        tokens: picker.tokens
        Layout.fillWidth: true
        text: picker.label
    }

    Flow {
        Layout.fillWidth: true
        spacing: picker.tokens.spaceMedium

        ColorDropdown {
            objectName: "colorDropdown"
            tokens: picker.tokens
            value: picker.value
            presets: picker.presets
            Accessible.name: picker.label
            onPicked: color => picker.picked(color)
        }

        SettingField {
            id: custom
            objectName: "customColor"
            tokens: picker.tokens
            text: picker.value
            placeholderText: "#RRGGBB"
            maximumLength: 7
            Accessible.name: qsTr("Custom color")

            onTextEdited: {
                invalid = false;
                if (picker.isColor(text))
                    picker.picked(text);
            }
            onEditingFinished: {
                invalid = text !== "" && !picker.isColor(text);
                if (text === "")
                    picker.picked("");
            }

            // Typing ends the binding on `text`, so other choices are copied in here.
            Connections {
                target: picker
                function onValueChanged() {
                    if (custom.text.toUpperCase() !== picker.value)
                        custom.text = picker.value;
                    custom.invalid = false;
                }
            }
        }
    }

    SettingsText {
        objectName: "colorError"
        tokens: picker.tokens
        Layout.fillWidth: true
        visible: custom.invalid
        text: qsTr("⚠ Type a color as # and six digits or letters A to F, such as #1F2430.")
        font.pixelSize: picker.tokens.fontMeta
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }
}
