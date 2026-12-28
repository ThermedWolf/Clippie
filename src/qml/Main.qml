import QtQuick

// The bar. The window keeps one size, large enough for the open grid, and only
// the panel inside it animates: resizing a Wayland surface every frame stutters.
OverlayWindow {
    id: window

    required property HistoryModel history
    required property BarController controller
    required property ClipboardMonitor clipboard
    required property HyprlandShortcuts shortcuts
    required property Theme theme

    readonly property int mode: controller.mode
    readonly property int targetWidth: {
        if (controller.browsing)
            return width;
        return mode === BarController.Buttons ? Math.min(width, buttons.implicitWidth) : designTokens.stripWidth;
    }
    readonly property int targetHeight: {
        if (controller.browsing)
            return historyView.implicitHeight;
        return mode === BarController.Buttons ? buttons.implicitHeight : designTokens.stripHeight;
    }

    width: Math.min(designTokens.maxPanelWidth, keys.Screen.width > 0 ? keys.Screen.width - 32 : designTokens.maxPanelWidth)
    height: 400
    title: "Clippie"
    grabsKeyboard: controller.browsing
    inputArea: Qt.rect(Math.floor((width - targetWidth) / 2), 0, targetWidth, targetHeight)
    // Shown only once it has its size: Wayland ends the app over a surface without one.
    Component.onCompleted: visible = true

    Tokens {
        id: designTokens
        theme: window.theme
    }

    Item {
        id: keys
        anchors.fill: parent
        focus: true

        Keys.onLeftPressed: window.controller.moveLeft()
        Keys.onRightPressed: window.controller.moveRight()
        Keys.onUpPressed: window.controller.moveUp()
        Keys.onDownPressed: window.controller.moveDown()
        Keys.onEscapePressed: window.controller.close()
        Keys.onReturnPressed: window.controller.chooseSelected()
        Keys.onEnterPressed: window.controller.chooseSelected()

        Rectangle {
            id: panel
            objectName: "panel"

            anchors.horizontalCenter: parent.horizontalCenter
            width: window.targetWidth
            height: window.targetHeight
            clip: true
            color: window.mode === BarController.Strip ? strip.color : designTokens.surface
            radius: window.mode === BarController.Strip ? designTokens.radiusSmall : designTokens.radius
            border.width: window.mode === BarController.Strip ? 0 : 1
            border.color: designTokens.border
            Accessible.role: Accessible.ToolBar
            Accessible.name: "Clippie"

            Behavior on width {
                NumberAnimation {
                    duration: designTokens.durationPanel
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on height {
                NumberAnimation {
                    duration: designTokens.durationPanel
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on color {
                ColorAnimation {
                    duration: designTokens.durationFast
                }
            }

            HoverHandler {
                onHoveredChanged: window.controller.setHovered(hovered)
            }

            ButtonRow {
                id: buttons
                anchors.horizontalCenter: parent.horizontalCenter
                visible: opacity > 0
                opacity: window.mode === BarController.Buttons ? 1 : 0
                enabled: window.mode === BarController.Buttons
                tokens: designTokens
                history: window.history
                controller: window.controller
                clipboard: window.clipboard
                problem: window.history.problem || window.shortcuts.problem

                Behavior on opacity {
                    NumberAnimation {
                        duration: designTokens.durationFast
                    }
                }
            }

            HistoryView {
                id: historyView
                anchors.horizontalCenter: parent.horizontalCenter
                width: window.width
                height: implicitHeight
                visible: opacity > 0
                opacity: window.controller.browsing ? 1 : 0
                enabled: window.controller.browsing
                tokens: designTokens
                history: window.history
                controller: window.controller

                Behavior on opacity {
                    NumberAnimation {
                        duration: designTokens.durationFast
                    }
                }
            }
        }

        // The resting bar's color: dimmed while paused, briefly accented when a copy is saved.
        QtObject {
            id: strip
            property bool justSaved: false
            readonly property color color: {
                if (justSaved)
                    return designTokens.accent;
                return window.clipboard.paused ? designTokens.border : designTokens.textMuted;
            }
        }
        Timer {
            id: savedFlash
            interval: 500
            onTriggered: strip.justSaved = false
        }
        Connections {
            target: window.history
            function onAdded() {
                strip.justSaved = true;
                savedFlash.restart();
            }
        }
    }

    // Clicking anywhere else closes the history. It sits one layer below the bar.
    OverlayWindow {
        objectName: "clickAway"
        coversScreen: true
        width: keys.Screen.width
        height: keys.Screen.height
        visible: window.controller.browsing

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onPressed: window.controller.close()
        }
    }
}
