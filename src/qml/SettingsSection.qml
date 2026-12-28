import QtQuick
import QtQuick.Layouts

// A group of settings, with a title when its page has more than one.
ColumnLayout {
    id: section

    required property Tokens tokens
    property string title: ""

    Layout.fillWidth: true
    spacing: tokens.spaceMedium

    SettingsText {
        tokens: section.tokens
        Layout.fillWidth: true
        Layout.bottomMargin: section.tokens.spaceSmall
        visible: text !== ""
        text: section.title
        font.pixelSize: section.tokens.fontHeading
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }
}
