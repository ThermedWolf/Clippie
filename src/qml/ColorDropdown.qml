pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T

// The list of the theme's color and the ready-made ones.
T.ComboBox {
    id: dropdown

    required property Tokens tokens
    // "#RRGGBB", or empty for the theme's color. Any other color than these shows as custom.
    required property string value
    // A list of {name, color}.
    required property var presets

    signal picked(string color)

    component Dot: Rectangle {
        implicitWidth: dropdown.tokens.iconSize
        implicitHeight: dropdown.tokens.iconSize
        radius: width / 2
        border.width: 1
        border.color: dropdown.tokens.textMuted
    }

    implicitWidth: 208
    implicitHeight: tokens.settingHeight
    leftPadding: tokens.spaceLarge
    rightPadding: tokens.spaceLarge
    focusPolicy: Qt.StrongFocus
    model: [
        {
            name: qsTr("Follow theme"),
            color: ""
        }
    ].concat(presets)
    currentIndex: model.findIndex(choice => choice.color === value)
    displayText: currentIndex < 0 ? qsTr("Custom color") : model[currentIndex].name
    onActivated: index => {
        picked(model[index].color);
        // Choosing sets the index, which ends its binding.
        currentIndex = Qt.binding(() => model.findIndex(choice => choice.color === value));
    }

    background: Rectangle {
        radius: dropdown.tokens.radiusCard
        color: dropdown.hovered ? dropdown.tokens.cardHover : dropdown.tokens.card
        border.width: dropdown.visualFocus ? dropdown.tokens.focusRing : 1
        border.color: dropdown.visualFocus ? dropdown.tokens.accent : dropdown.tokens.textMuted
    }

    contentItem: Item {
        Dot {
            id: chosenDot
            anchors.verticalCenter: parent.verticalCenter
            visible: dropdown.value !== ""
            color: dropdown.value || "transparent"
        }
        Text {
            anchors.left: chosenDot.visible ? chosenDot.right : parent.left
            anchors.leftMargin: chosenDot.visible ? dropdown.tokens.spaceMedium : 0
            anchors.right: arrow.left
            anchors.verticalCenter: parent.verticalCenter
            text: dropdown.displayText
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: dropdown.tokens.text
            font.pixelSize: dropdown.tokens.fontBody
        }
        Text {
            id: arrow
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: dropdown.popup.visible ? "▴" : "▾"
            color: dropdown.tokens.textMuted
            font.pixelSize: dropdown.tokens.fontBody
        }
    }

    delegate: T.ItemDelegate {
        id: option

        required property var modelData
        required property int index
        readonly property bool chosen: dropdown.currentIndex === index

        objectName: modelData.color === "" ? "themeColor" : "color-" + modelData.color
        width: ListView.view.width
        height: dropdown.tokens.settingHeight
        leftPadding: dropdown.tokens.spaceMedium
        rightPadding: dropdown.tokens.spaceMedium
        highlighted: dropdown.highlightedIndex === index
        Accessible.name: modelData.name
        Accessible.selected: chosen

        background: Rectangle {
            radius: dropdown.tokens.radiusCard - dropdown.tokens.spaceSmall
            color: option.highlighted || option.hovered ? dropdown.tokens.cardHover : "transparent"
        }
        contentItem: Item {
            Dot {
                id: dot
                anchors.verticalCenter: parent.verticalCenter
                opacity: option.modelData.color === "" ? 0 : 1
                color: option.modelData.color || "transparent"
            }
            Text {
                anchors.left: dot.right
                anchors.leftMargin: dropdown.tokens.spaceMedium
                anchors.verticalCenter: parent.verticalCenter
                text: option.modelData.name
                textFormat: Text.PlainText
                color: dropdown.tokens.text
                font.pixelSize: dropdown.tokens.fontBody
            }
            Text {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: option.chosen
                text: "✓"
                color: dropdown.tokens.text
                font.pixelSize: dropdown.tokens.fontBody
            }
        }
    }

    popup: T.Popup {
        y: dropdown.height + dropdown.tokens.spaceSmall
        width: dropdown.width
        // Stays inside the window, and scrolls when the list is longer.
        margins: dropdown.tokens.spaceMedium
        implicitHeight: Math.min(contentItem.implicitHeight + 2 * padding, 8 * dropdown.tokens.settingHeight)
        padding: dropdown.tokens.spaceSmall

        contentItem: ListView {
            id: list
            objectName: "colorList"
            implicitHeight: contentHeight
            clip: true
            model: dropdown.delegateModel
            currentIndex: dropdown.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds

            GlidingWheel {
                tokens: dropdown.tokens
                view: list
            }
        }
        background: Rectangle {
            radius: dropdown.tokens.radiusCard
            color: dropdown.tokens.surface
            border.width: 1
            border.color: dropdown.tokens.border
        }
    }

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }
}
