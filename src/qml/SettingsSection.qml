import QtQuick
import QtQuick.Layouts

// A titled group of settings.
ColumnLayout {
    id: section

    required property Tokens tokens
    required property string title

    Layout.fillWidth: true
    spacing: tokens.spaceMedium

    SettingsText {
        tokens: section.tokens
        Layout.fillWidth: true
        Layout.bottomMargin: section.tokens.spaceSmall
        text: section.title
        font.pixelSize: section.tokens.fontHeading
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }
}
