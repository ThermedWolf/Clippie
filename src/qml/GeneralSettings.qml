pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// How Clippie starts and stops, and which language it speaks.
SettingsSection {
    id: page

    required property Settings settings
    required property Autostart autostart

    SettingsText {
        tokens: page.tokens
        text: qsTr("Language")
    }
    Flow {
        Layout.fillWidth: true
        spacing: page.tokens.spaceMedium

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
                tokens: page.tokens
                text: modelData.name
                chosen: page.settings.language === modelData.code
                onClicked: page.settings.language = modelData.code
            }
        }
    }
    SettingSwitch {
        objectName: "autostartSwitch"
        tokens: page.tokens
        enabled: page.autostart.available
        text: qsTr("Start when I log in")
        checked: page.autostart.enabled
        onToggled: page.autostart.enabled = checked
    }
    SettingsText {
        tokens: page.tokens
        Layout.fillWidth: true
        visible: text !== ""
        text: {
            if (!page.autostart.available)
                return qsTr("Available once Clippie is installed.");
            return page.autostart.failed ? qsTr("⚠ This could not be changed. Check your system's settings for startup apps.") : "";
        }
        font.pixelSize: page.tokens.fontMeta
        color: page.tokens.textMuted
    }
    ChoiceButton {
        objectName: "quitButton"
        tokens: page.tokens
        Layout.topMargin: page.tokens.spaceExtraLarge
        text: qsTr("Quit Clippie")
        Accessible.role: Accessible.Button
        Accessible.checkable: false
        onClicked: Qt.quit()
    }
    SettingsText {
        tokens: page.tokens
        Layout.fillWidth: true
        text: qsTr("The bar disappears, and nothing is saved or shared until you start Clippie again.")
        font.pixelSize: page.tokens.fontMeta
        color: page.tokens.textMuted
    }
}
