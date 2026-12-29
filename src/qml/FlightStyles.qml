pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// The two ways a copy or a paste can fly, each with an example of what it looks like.
RowLayout {
    id: choice

    required property Tokens tokens
    required property Dock dock
    // One of Settings.FlightStyle.
    required property int style
    property bool pastes: false

    signal picked(style: int)

    Layout.fillWidth: true
    Layout.bottomMargin: tokens.spaceLarge
    spacing: tokens.spaceLarge
    uniformCellSizes: true

    Repeater {
        model: [
            {
                style: Settings.Letters,
                id: "letters",
                name: qsTr("Letters")
            },
            {
                style: Settings.Card,
                id: "card",
                name: qsTr("Card")
            }
        ]

        delegate: FlightPreview {
            required property var modelData

            objectName: "style-" + modelData.id
            Layout.fillWidth: true
            tokens: choice.tokens
            dock: choice.dock
            style: modelData.style
            pastes: choice.pastes
            text: modelData.name
            chosen: choice.style === modelData.style
            onClicked: choice.picked(modelData.style)
        }
    }
}
