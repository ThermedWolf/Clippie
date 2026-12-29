pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// How Clippie starts and stops, which language it speaks and what it does with private copies.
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
        text: page.autostart.failed ? qsTr("⚠ This could not be changed. Check your system's settings for startup apps.") : ""
        font.pixelSize: page.tokens.fontMeta
        color: page.tokens.textMuted
    }
    SettingSwitch {
        objectName: "keepPrivateSwitch"
        tokens: page.tokens
        text: qsTr("Keep private copies until Clippie closes")
        checked: page.settings.keepPrivate
        Accessible.description: keepPrivateText.text
        onToggled: page.settings.keepPrivate = checked
    }
    SettingsText {
        id: keepPrivateText
        tokens: page.tokens
        Layout.fillWidth: true
        text: qsTr("Passwords and other copies that an app marks as private. Your history shows them as dots. They are never saved to disk, and turning this off removes them.")
        font.pixelSize: page.tokens.fontMeta
        color: page.tokens.textMuted
    }
    SettingSwitch {
        objectName: "showPrivateLengthSwitch"
        tokens: page.tokens
        enabled: page.settings.keepPrivate
        text: qsTr("Show the length of private copies")
        checked: page.settings.showPrivateLength
        Accessible.description: showPrivateLengthText.text
        onToggled: page.settings.showPrivateLength = checked
    }
    SettingsText {
        id: showPrivateLengthText
        tokens: page.tokens
        Layout.fillWidth: true
        text: qsTr("Helps you tell them apart. Turn it off if nobody should see how long a password is.")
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
    SettingsText {
        objectName: "versionText"
        tokens: page.tokens
        Layout.fillWidth: true
        Layout.topMargin: page.tokens.spaceExtraLarge
        text: qsTr("Version %1").arg(Qt.application.version)
        font.pixelSize: page.tokens.fontMeta
        color: page.tokens.textMuted
    }
}
