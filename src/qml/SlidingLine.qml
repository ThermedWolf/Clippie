import QtQuick

// The line under the open tab. On the way to another one its front runs ahead and its back
// catches up, as in the Android app (ui/Tabs.kt).
Rectangle {
    id: line

    required property Tokens tokens
    // The open tab, and the width of the line under it.
    required property Item target
    required property real targetWidth

    readonly property real targetLeft: target.x + (target.width - targetWidth) / 2
    readonly property real targetRight: targetLeft + targetWidth
    // Where it left from, and how far it is on the way from there.
    property real fromLeft: 0
    property real fromRight: 0
    property real progress: 1
    property bool goesRight: true

    function between(from: real, to: real, isFront: bool): real {
        const part = isFront ? 1 - Math.pow(1 - progress, 4) : Math.pow(progress, 3);
        return from + (to - from) * part;
    }

    // Call before the target changes.
    function leave(next: Item): void {
        // Tabs wrap in a narrow window, and a line cannot slide to another row.
        const slides = next.y === target.y;
        fromLeft = x;
        fromRight = x + width;
        goesRight = next.x > x;
        slide.stop();
        progress = slides ? 0 : 1;
        if (slides)
            slide.start();
    }

    x: between(fromLeft, targetLeft, !goesRight)
    y: target.y + target.height - height
    width: between(fromRight, targetRight, goesRight) - x
    height: 3
    radius: height / 2
    color: tokens.accent

    NumberAnimation {
        id: slide
        target: line
        property: "progress"
        to: 1
        duration: line.tokens.durationTabSlide
    }
}
