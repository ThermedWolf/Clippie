pragma ComponentBehavior: Bound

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

        ChoiceButton {
            objectName: "themeColor"
            tokens: picker.tokens
            height: picker.tokens.settingHeight
            text: qsTr("Follow theme")
            chosen: picker.value === ""
            onClicked: picker.picked("")
        }

        Repeater {
            model: picker.presets

            delegate: Item {
                id: swatch

                required property var modelData
                readonly property bool chosen: picker.value === modelData.color

                function pick(): void {
                    picker.picked(modelData.color);
                }

                width: picker.tokens.settingHeight
                height: picker.tokens.settingHeight
                activeFocusOnTab: true
                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData.name
                Accessible.checkable: true
                Accessible.checked: chosen
                Accessible.onPressAction: pick()
                Keys.onSpacePressed: pick()
                Keys.onReturnPressed: pick()

                Rectangle {
                    anchors.centerIn: parent
                    width: picker.tokens.swatchSize + 8
                    height: width
                    radius: width / 2
                    color: "transparent"
                    visible: swatch.chosen || swatch.activeFocus
                    border.width: picker.tokens.focusRing
                    border.color: swatch.activeFocus ? picker.tokens.text : picker.tokens.accent
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: picker.tokens.swatchSize
                    height: width
                    radius: width / 2
                    color: swatch.modelData.color
                    border.width: 1
                    border.color: picker.tokens.textMuted

                    // A second sign besides the ring, for when the colors are close.
                    Text {
                        anchors.centerIn: parent
                        visible: swatch.chosen
                        text: "✓"
                        color: picker.tokens.readableOn(swatch.modelData.color)
                        font.pixelSize: picker.tokens.fontBody
                    }
                }
                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    onTapped: swatch.pick()
                }
            }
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
