import QtQuick

// Scrolls `view` up and down with the wheel. One step moves as far as in a browser: Qt's own
// scrolling is shorter and drops part of a quick turn.
WheelHandler {
    id: wheel

    required property Tokens tokens
    required property Flickable view

    function scrollBy(distance: real): void {
        const from = glide.running ? glide.to : view.contentY;
        const end = view.originY + Math.max(0, view.contentHeight - view.height);
        glide.stop();
        glide.to = Math.max(view.originY, Math.min(end, from + distance));
        glide.start();
    }
    function stop(): void {
        glide.stop();
    }

    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    onWheel: event => scrollBy(-event.angleDelta.y)

    property NumberAnimation motion: NumberAnimation {
        id: glide
        target: wheel.view
        property: "contentY"
        duration: wheel.tokens.durationFast
        easing.type: Easing.OutCubic
    }
    // Dragging takes over.
    property Connections dragging: Connections {
        target: wheel.view
        function onMovementStarted(): void {
            wheel.stop();
        }
    }
}
