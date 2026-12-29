pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// Where the bar sits, its colors, and what moves.
ColumnLayout {
    id: page

    required property Tokens tokens
    required property Settings settings

    spacing: tokens.spaceSection

    // The examples have the bar where the user has it.
    Dock {
        id: exampleDock
        tokens: page.tokens
        side: page.settings.barSide
    }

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
                    name: qsTr("Black"),
                    color: "#000000"
                },
                {
                    name: qsTr("Graphite"),
                    color: "#2B2B2E"
                },
                {
                    name: qsTr("Slate"),
                    color: "#2F3B4C"
                },
                {
                    name: qsTr("Navy"),
                    color: "#14284B"
                },
                {
                    name: qsTr("Teal"),
                    color: "#0F3D44"
                },
                {
                    name: qsTr("Forest"),
                    color: "#1B3A2F"
                },
                {
                    name: qsTr("Olive"),
                    color: "#34381C"
                },
                {
                    name: qsTr("Coffee"),
                    color: "#3B2A20"
                },
                {
                    name: qsTr("Burgundy"),
                    color: "#4A1C2A"
                },
                {
                    name: qsTr("Plum"),
                    color: "#43233F"
                },
                {
                    name: qsTr("Sand"),
                    color: "#EFE6D2"
                },
                {
                    name: qsTr("Silver"),
                    color: "#E4E7EC"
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
                    name: qsTr("Sky"),
                    color: "#38BDF8"
                },
                {
                    name: qsTr("Teal"),
                    color: "#2DD4BF"
                },
                {
                    name: qsTr("Green"),
                    color: "#3FB97F"
                },
                {
                    name: qsTr("Lime"),
                    color: "#A3E635"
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
                    name: qsTr("Coral"),
                    color: "#FF6F61"
                },
                {
                    name: qsTr("Red"),
                    color: "#E5484D"
                },
                {
                    name: qsTr("Pink"),
                    color: "#E85D9E"
                },
                {
                    name: qsTr("Purple"),
                    color: "#A970F0"
                },
                {
                    name: qsTr("Indigo"),
                    color: "#7C83FF"
                }
            ]
            onPicked: color => page.settings.accentColor = color
        }
    }

    SettingsSection {
        tokens: page.tokens
        title: qsTr("Animations")

        SettingsText {
            tokens: page.tokens
            Layout.fillWidth: true
            text: qsTr("Point at an example to see it move.")
            font.pixelSize: page.tokens.fontMeta
            color: page.tokens.textMuted
        }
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
        FlightStyles {
            objectName: "copyStyle"
            tokens: page.tokens
            dock: exampleDock
            enabled: page.settings.animateCopy
            style: page.settings.copyStyle
            onPicked: style => page.settings.copyStyle = style
        }
        SettingSwitch {
            objectName: "animatePasteSwitch"
            tokens: page.tokens
            text: qsTr("Show pastes flying in")
            checked: page.settings.animatePaste
            onToggled: page.settings.animatePaste = checked
        }
        FlightStyles {
            objectName: "pasteStyle"
            tokens: page.tokens
            dock: exampleDock
            pastes: true
            enabled: page.settings.animatePaste
            style: page.settings.pasteStyle
            onPicked: style => page.settings.pasteStyle = style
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
