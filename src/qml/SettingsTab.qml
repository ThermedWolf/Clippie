import QtQuick
import QtQuick.Templates as T

// The name of one page of the settings, underlined while that page is open.
T.AbstractButton {
    id: tab

    required property Tokens tokens
    property bool current: false
    // Something on this page waits for the user. The open page shows that itself.
    property bool needsAttention: false
    readonly property bool marked: needsAttention && !current

    implicitWidth: label.implicitWidth + 2 * tokens.spaceLarge
    implicitHeight: tokens.settingHeight
    // Tab goes to the open page's name only; the arrow keys go along the others.
    focusPolicy: current ? Qt.StrongFocus : Qt.ClickFocus
    Accessible.role: Accessible.PageTab
    Accessible.name: marked ? qsTr("%1, needs your attention").arg(text) : text
    Accessible.selectable: true
    Accessible.selected: current

    background: Rectangle {
        radius: tab.tokens.radiusCard
        color: tab.hovered && !tab.current ? tab.tokens.card : "transparent"
        border.width: tab.visualFocus ? tab.tokens.focusRing : 0
        border.color: tab.tokens.accent

        Rectangle {
            visible: tab.current
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: label.implicitWidth
            height: 3
            radius: height / 2
            color: tab.tokens.accent
        }
        // In the space beside the name, so nothing moves when it appears.
        Rectangle {
            objectName: "tabMarker"
            visible: tab.marked
            x: parent.width - width - 2
            y: tab.tokens.spaceMedium
            width: 8
            height: 8
            radius: 4
            color: tab.tokens.accent
        }
    }

    contentItem: Text {
        id: label
        text: tab.text
        textFormat: Text.PlainText
        color: tab.current || tab.hovered ? tab.tokens.text : tab.tokens.textMuted
        font.pixelSize: tab.tokens.fontBody
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }
}
