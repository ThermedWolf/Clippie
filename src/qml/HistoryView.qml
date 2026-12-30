pragma ComponentBehavior: Bound

import QtQuick

// The saved copies: one row along the bar, or several that grow away from its edge. The
// newest is always next to the bar.
Item {
    id: view

    required property Tokens tokens
    required property HistoryModel history
    required property BarController controller
    required property Dock dock
    // What the window can hold.
    required property size room
    required property bool showsPrivateLength

    readonly property bool grid: controller.mode === BarController.Grid
    readonly property bool upright: dock.upright
    readonly property int rows: grid ? tokens.gridRows : 1
    // The cards along the bar share the room there is.
    readonly property int cardWidth: upright ? tokens.uprightCardWidth : share(room.width - 2 * tokens.spaceLarge)
    readonly property int cardHeight: upright ? Math.min(tokens.cardHeight, share(room.height - hint.height - 2 * tokens.spaceLarge - tokens.spaceMedium)) : tokens.cardHeight
    readonly property int cellWidth: cardWidth + tokens.spaceMedium
    readonly property int cellHeight: cardHeight + tokens.spaceMedium
    readonly property int listWidth: upright ? rows * cellWidth - tokens.spaceMedium : room.width - 2 * tokens.spaceLarge
    readonly property int listHeight: (upright ? controller.columns : rows) * cellHeight - tokens.spaceMedium

    // The keys that select, show more and go back.
    readonly property var arrows: {
        switch (dock.side) {
        case Qt.LeftEdge:
            return {
                along: "↑ ↓",
                away: "→",
                back: "←"
            };
        case Qt.RightEdge:
            return {
                along: "↑ ↓",
                away: "←",
                back: "→"
            };
        case Qt.BottomEdge:
            return {
                along: "← →",
                away: "↑",
                back: "↓"
            };
        default:
            return {
                along: "← →",
                away: "↓",
                back: "↑"
            };
        }
    }

    function share(length: real): int {
        return Math.floor((length + tokens.spaceMedium) / controller.columns) - tokens.spaceMedium;
    }

    // Down on the wheel goes to older copies, also in a list that scrolls sideways.
    function scrollSideways(list: Flickable, distance: real): void {
        const furthest = list.originX + Math.max(0, list.contentWidth - list.width);
        const direction = dock.side === Qt.RightEdge ? -1 : 1;
        list.contentX = Math.max(list.originX, Math.min(furthest, list.contentX - direction * distance));
    }

    implicitWidth: listWidth + 2 * tokens.spaceLarge
    implicitHeight: listHeight + hint.height + 2 * tokens.spaceLarge + tokens.spaceMedium

    ListView {
        id: rowList
        objectName: "rowList"
        x: view.tokens.spaceLarge
        y: view.tokens.spaceLarge
        width: view.listWidth
        height: view.listHeight
        visible: !view.grid && view.history.count > 0
        orientation: view.upright ? ListView.Vertical : ListView.Horizontal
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
            height: view.cardHeight
            showsLength: view.showsPrivateLength
            selected: ListView.isCurrentItem
            onClicked: view.controller.choose(index)
        }

        WheelHandler {
            enabled: !view.upright
            orientation: Qt.Vertical
            onWheel: event => view.scrollSideways(rowList, event.angleDelta.y)
        }
    }

    GridView {
        id: gridList
        objectName: "gridList"
        x: view.tokens.spaceLarge
        y: view.tokens.spaceLarge
        // The space after the last card along the bar has to fit as well.
        width: view.upright ? view.listWidth : view.controller.columns * cellWidth
        height: view.upright ? view.controller.columns * cellHeight : view.listHeight
        visible: view.grid && view.history.count > 0
        cellWidth: view.cellWidth
        cellHeight: view.cellHeight
        flow: view.upright ? GridView.FlowTopToBottom : GridView.FlowLeftToRight
        layoutDirection: view.dock.side === Qt.RightEdge ? Qt.RightToLeft : Qt.LeftToRight
        verticalLayoutDirection: view.dock.side === Qt.BottomEdge ? GridView.BottomToTop : GridView.TopToBottom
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
            required property bool isPrivate
            required property int privateLength
            required property string image
            required property size imageSize
            required property int fileCount
            required property real fileSize

            width: gridList.cellWidth
            height: gridList.cellHeight

            ClipCard {
                tokens: view.tokens
                // The first row touches the side of the list the bar is on.
                x: view.dock.side === Qt.RightEdge ? view.tokens.spaceMedium : 0
                y: view.dock.side === Qt.BottomEdge ? view.tokens.spaceMedium : 0
                width: view.cardWidth
                height: view.cardHeight
                preview: cell.preview
                copiedAt: cell.copiedAt
                isPrivate: cell.isPrivate
                privateLength: cell.privateLength
                image: cell.image
                imageSize: cell.imageSize
                fileCount: cell.fileCount
                fileSize: cell.fileSize
                showsLength: view.showsPrivateLength
                selected: cell.GridView.isCurrentItem
                onClicked: view.controller.choose(cell.index)
            }
        }

        WheelHandler {
            enabled: view.upright
            orientation: Qt.Vertical
            onWheel: event => view.scrollSideways(gridList, event.angleDelta.y)
        }
    }

    Text {
        objectName: "emptyText"
        anchors.horizontalCenter: parent.horizontalCenter
        y: view.tokens.spaceLarge
        width: view.listWidth
        height: view.listHeight
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        visible: view.history.count === 0
        text: qsTr("Nothing saved yet. What you copy appears here.")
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
        // One below the other when there is only one card of room.
        text: {
            const arrows = view.arrows;
            const actions = view.grid ? [qsTr("Arrows: select"), qsTr("Enter: paste"), qsTr("Esc: close")] : [qsTr("%1: select").arg(arrows.along), qsTr("%1: show more").arg(arrows.away), qsTr("%1 or Esc: close").arg(arrows.back), qsTr("Enter: paste")];
            return actions.join(view.upright && !view.grid ? "\n" : "    ");
        }
        horizontalAlignment: Text.AlignHCenter
        textFormat: Text.PlainText
        color: view.tokens.textMuted
        font.pixelSize: view.tokens.fontMeta
    }
}
