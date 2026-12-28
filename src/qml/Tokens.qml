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

    readonly property int radius: theme.radius
    readonly property int radiusSmall: Math.min(4, theme.radius)

    readonly property int spaceSmall: 4
    readonly property int spaceMedium: 8
    readonly property int spaceLarge: 12

    readonly property int fontBody: 14
    readonly property int fontMeta: 12

    readonly property int stripWidth: 120
    readonly property int stripHeight: 6
    readonly property int buttonHeight: 32
    readonly property int cardHeight: 88
    readonly property int gridRows: 3
    readonly property int maxPanelWidth: 920

    readonly property int durationFast: 120
    readonly property int durationPanel: 220
}
