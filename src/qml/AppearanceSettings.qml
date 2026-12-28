pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// Where the bar sits, its colors, and what moves.
ColumnLayout {
    id: page

    required property Tokens tokens
    required property Settings settings

    spacing: tokens.spaceSection

    SettingsSection {
        tokens: page.tokens
        title: qsTr("Bar position")

        Flow {
            Layout.fillWidth: true
            spacing: page.tokens.spaceMedium

            Repeater {
                model: [
                    {
                        side: Qt.TopEdge,
                        id: "top",
                        name: qsTr("Top")
                    },
                    {
                        side: Qt.LeftEdge,
                        id: "left",
                        name: qsTr("Left")
                    },
                    {
                        side: Qt.RightEdge,
                        id: "right",
                        name: qsTr("Right")
                    },
                    {
                        side: Qt.BottomEdge,
                        id: "bottom",
                        name: qsTr("Bottom")
                    }
                ]

                delegate: ChoiceButton {
                    required property var modelData

                    objectName: "barSide-" + modelData.id
                    tokens: page.tokens
                    text: modelData.name
                    chosen: page.settings.barSide === modelData.side
                    onClicked: page.settings.barSide = modelData.side
                }
            }
        }
    }

    SettingsSection {
        tokens: page.tokens
        title: qsTr("Colors")

        ColorChoice {
            objectName: "barColor"
            tokens: page.tokens
            label: qsTr("Bar")
            value: page.settings.barColor
            presets: [
                {
                    name: qsTr("Charcoal"),
                    color: "#1F2430"
                },
                {
                    name: qsTr("Navy"),
                    color: "#14284B"
                },
                {
                    name: qsTr("Forest"),
                    color: "#1B3A2F"
                },
                {
                    name: qsTr("Plum"),
                    color: "#43233F"
                },
                {
                    name: qsTr("White"),
                    color: "#FFFFFF"
                }
            ]
            onPicked: color => page.settings.barColor = color
        }
        ColorChoice {
            objectName: "accentColor"
            tokens: page.tokens
            label: qsTr("Highlights")
            value: page.settings.accentColor
            presets: [
                {
                    name: qsTr("Blue"),
                    color: "#4C8DFF"
                },
                {
                    name: qsTr("Green"),
                    color: "#3FB97F"
                },
                {
                    name: qsTr("Yellow"),
                    color: "#F2C230"
                },
                {
                    name: qsTr("Orange"),
                    color: "#F08A3C"
                },
                {
                    name: qsTr("Pink"),
                    color: "#E85D9E"
                }
            ]
            onPicked: color => page.settings.accentColor = color
        }
    }

    SettingsSection {
        tokens: page.tokens
        title: qsTr("Animations")

        SettingSwitch {
            objectName: "animateBarSwitch"
            tokens: page.tokens
            text: qsTr("Slide the bar open and closed")
            checked: page.settings.animateBar
            onToggled: page.settings.animateBar = checked
        }
        SettingSwitch {
            objectName: "animateCopySwitch"
            tokens: page.tokens
            text: qsTr("Show new copies going to the bar")
            checked: page.settings.animateCopy
            onToggled: page.settings.animateCopy = checked
        }
        SettingSwitch {
            objectName: "animatePasteSwitch"
            tokens: page.tokens
            text: qsTr("Show pastes flying into the window")
            checked: page.settings.animatePaste
            onToggled: page.settings.animatePaste = checked
        }
        SettingSwitch {
            objectName: "animateTypingSwitch"
            tokens: page.tokens
            text: qsTr("Type short pastes letter by letter")
            checked: page.settings.animateTyping
            onToggled: page.settings.animateTyping = checked
        }
    }
}
