import QtQuick

// The edge of the screen the bar sits on. What belongs to the bar asks here for its
// place, so only this file knows what each edge means.
QtObject {
    id: dock

    required property Tokens tokens
    // Qt.TopEdge, Qt.LeftEdge, Qt.RightEdge or Qt.BottomEdge.
    property int side: Qt.TopEdge

    // On the left and right the bar stands up, so everything in it goes from top to bottom.
    readonly property bool upright: side === Qt.LeftEdge || side === Qt.RightEdge
    readonly property int thickness: upright ? tokens.stripThicknessUpright : tokens.stripThickness
    // How far the resting bar is from the edge of the whole screen: desktop panels come first.
    readonly property int panelGap: {
        if (side === Qt.TopEdge)
            return tokens.topPanelHeight;
        return side === Qt.BottomEdge && Qt.platform.os === "windows" ? tokens.taskbarHeight : 0;
    }

    // The place of something `inner` wide in a window `outer` wide: `gap` away from the
    // bar's edge, or in the middle when the bar is on another edge.
    function placeX(outer: real, inner: real, gap: real): real {
        if (side === Qt.LeftEdge)
            return gap;
        return side === Qt.RightEdge ? outer - inner - gap : Math.floor((outer - inner) / 2);
    }

    // The same from top to bottom.
    function placeY(outer: real, inner: real, gap: real): real {
        if (side === Qt.TopEdge)
            return gap;
        return side === Qt.BottomEdge ? outer - inner - gap : Math.floor((outer - inner) / 2);
    }

    // The lit strip in a window that covers the whole screen.
    function litStrip(screenWidth: real, screenHeight: real): rect {
        const width = upright ? thickness : tokens.stripActiveLength;
        const height = upright ? tokens.stripActiveLength : thickness;
        return Qt.rect(placeX(screenWidth, width, panelGap), placeY(screenHeight, height, panelGap), width, height);
    }
}
