import QtQuick

// Every color, size and duration the bar uses, derived from the desktop theme.
QtObject {
    id: tokens

    required property Theme theme

    readonly property color surface: theme.background
    readonly property color card: Qt.tint(surface, Qt.alpha(theme.foreground, 0.07))
    readonly property color cardHover: Qt.tint(surface, Qt.alpha(theme.foreground, 0.14))
    readonly property color border: Qt.tint(surface, Qt.alpha(theme.foreground, 0.22))
    readonly property color text: theme.foreground
    readonly property color textMuted: Qt.tint(surface, Qt.alpha(theme.foreground, 0.75))
    readonly property color accent: theme.accent
    readonly property color accentText: theme.accentForeground

    // Clippie keeps its own rounded shape, whatever corners the desktop uses.
    // Nested corners share a centre: outer radius = inner radius + the gap between them.
    readonly property int radiusCard: 12
    readonly property int radiusButton: buttonHeight / 2
    readonly property int radiusPanel: radiusCard + spaceLarge
    readonly property int radiusStrip: stripHeight / 2

    readonly property int spaceSmall: 4
    readonly property int spaceMedium: 8
    readonly property int spaceLarge: 12
    readonly property int spaceExtraLarge: 16

    readonly property int fontBody: 14
    readonly property int fontMeta: 12

    readonly property int stripWidth: 120
    readonly property int stripActiveWidth: 168
    readonly property int stripHeight: 6
    readonly property int buttonHeight: 32
    readonly property int cardHeight: 88
    readonly property int gridRows: 3
    readonly property int maxPanelWidth: 920

    readonly property int flightMinWidth: 72
    readonly property int flightMinHeight: 36
    readonly property int flightMaxWidth: 420
    readonly property int flightMaxHeight: 160
    // Just below a desktop panel, where the bar docks.
    readonly property int flightTargetY: 26

    readonly property int durationFast: 120
    readonly property int durationPanel: 220
    readonly property int durationFlight: 380
    readonly property int durationFlash: 500
}
