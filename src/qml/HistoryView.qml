pragma ComponentBehavior: Bound

import QtQuick

// The saved copies: one sideways-scrolling row, or a grid of several rows.
Item {
    id: view

    required property Tokens tokens
    required property HistoryModel history
    required property BarController controller

    readonly property bool grid: controller.mode === BarController.Grid
    readonly property int cardWidth: Math.floor((width - 2 * tokens.spaceLarge + tokens.spaceMedium) / controller.columns) - tokens.spaceMedium
    readonly property int cellHeight: tokens.cardHeight + tokens.spaceMedium
    readonly property int listHeight: grid ? tokens.gridRows * cellHeight - tokens.spaceMedium : tokens.cardHeight

    implicitHeight: listHeight + hint.implicitHeight + 2 * tokens.spaceLarge + tokens.spaceMedium

    ListView {
        id: rowList
        objectName: "rowList"
        x: view.tokens.spaceLarge
        y: view.tokens.spaceLarge
        width: view.width - 2 * view.tokens.spaceLarge
        height: view.tokens.cardHeight
        visible: !view.grid && view.history.count > 0
        orientation: ListView.Horizontal
        spacing: view.tokens.spaceMedium
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: view.history
        currentIndex: view.controller.selected
        highlightMoveDuration: view.tokens.durationPanel
        highlightMoveVelocity: -1

        delegate: ClipCard {
            required property int index

            tokens: view.tokens
            width: view.cardWidth
            height: view.tokens.cardHeight
            selected: ListView.isCurrentItem
            onClicked: view.controller.choose(index)
        }

        // Wheel down goes to older copies, on the right.
        WheelHandler {
            orientation: Qt.Vertical
            onWheel: event => {
                const furthest = Math.max(0, rowList.contentWidth - rowList.width);
                rowList.contentX = Math.max(0, Math.min(furthest, rowList.contentX - event.angleDelta.y));
            }
        }
    }

    GridView {
        id: gridList
        objectName: "gridList"
        x: view.tokens.spaceLarge
        y: view.tokens.spaceLarge
        width: view.controller.columns * cellWidth
        height: view.tokens.gridRows * view.cellHeight - view.tokens.spaceMedium
        visible: view.grid && view.history.count > 0
        cellWidth: view.cardWidth + view.tokens.spaceMedium
        cellHeight: view.cellHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: view.history
        currentIndex: view.controller.selected
        highlightMoveDuration: view.tokens.durationPanel

        delegate: Item {
            id: cell

            required property int index
            required property string preview
            required property date copiedAt

            width: gridList.cellWidth
            height: gridList.cellHeight

            ClipCard {
                tokens: view.tokens
                width: view.cardWidth
                height: view.tokens.cardHeight
                preview: cell.preview
                copiedAt: cell.copiedAt
                selected: cell.GridView.isCurrentItem
                onClicked: view.controller.choose(cell.index)
            }
        }
    }

    Text {
        objectName: "emptyText"
        anchors.horizontalCenter: parent.horizontalCenter
        y: view.tokens.spaceLarge
        height: view.listHeight
        verticalAlignment: Text.AlignVCenter
        visible: view.history.count === 0
        text: qsTr("Nothing saved yet. Copy some text and it appears here.")
        textFormat: Text.PlainText
        color: view.tokens.text
        font.pixelSize: view.tokens.fontBody
    }

    Text {
        id: hint
        anchors {
            horizontalCenter: parent.horizontalCenter
            bottom: parent.bottom
            bottomMargin: view.tokens.spaceLarge
        }
        text: view.grid ? qsTr("Arrows: select    Enter: paste    Esc: close") : qsTr("← →: select    ↓: show more    ↑ or Esc: close    Enter: paste")
        textFormat: Text.PlainText
        color: view.tokens.textMuted
        font.pixelSize: view.tokens.fontMeta
    }
}
