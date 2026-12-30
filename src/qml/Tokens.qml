import QtQuick

// Every color, size and duration Clippie uses: the desktop theme, with the user's own choices on top.
QtObject {
    id: tokens

    required property Theme theme

    // "#RRGGBB", or empty to follow the theme.
    property string customSurface: ""
    property string customAccent: ""
    property bool animated: true

    // Black or white, whichever is easier to read on `background` (WCAG luminance).
    function readableOn(background: color): color {
        const linear = value => value <= 0.04045 ? value / 12.92 : Math.pow((value + 0.055) / 1.055, 2.4);
        const luminance = 0.2126 * linear(background.r) + 0.7152 * linear(background.g) + 0.0722 * linear(background.b);
        return luminance > 0.179 ? "black" : "white";
    }

    readonly property color surface: customSurface || theme.background
    readonly property color card: Qt.tint(surface, Qt.alpha(text, 0.07))
    readonly property color cardHover: Qt.tint(surface, Qt.alpha(text, 0.14))
    readonly property color border: Qt.tint(surface, Qt.alpha(text, 0.22))
    // Over what a pop-up keeps out of reach.
    readonly property color scrim: Qt.alpha(surface, 0.75)
    readonly property color text: customSurface ? readableOn(surface) : theme.foreground
    readonly property color textMuted: Qt.tint(surface, Qt.alpha(text, 0.75))
    readonly property color accent: customAccent || theme.accent
    // The resting bar has no text to stand out, so a theme color needs more contrast.
    readonly property color strip: customSurface ? surface : textMuted
    readonly property color stripPaused: customSurface ? Qt.alpha(surface, 0.4) : border
    readonly property color accentText: readableOn(accent)

    // Clippie keeps its own rounded shape, whatever corners the desktop uses.
    // Nested corners share a centre: outer radius = inner radius + the gap between them.
    readonly property int radiusCard: 12
    readonly property int radiusButton: buttonHeight / 2
    readonly property int radiusPanel: radiusCard + spaceLarge

    readonly property int spaceSmall: 4
    readonly property int spaceMedium: 8
    readonly property int spaceLarge: 12
    readonly property int spaceExtraLarge: 16
    readonly property int spaceSection: 32

    readonly property int fontBody: 14
    readonly property int fontMeta: 12
    readonly property int fontHeading: 18

    readonly property int stripLength: 120
    readonly property int stripActiveLength: 168
    readonly property int stripThickness: 6
    // On the left and right the pointer comes in from the side, with less length to aim at.
    readonly property int stripThicknessUpright: 8
    readonly property int pulseLength: 72
    readonly property int buttonHeight: 32
    // A button that shows only its icon.
    readonly property int iconButtonSize: 40
    readonly property int iconSize: 20
    // The lock of a private copy, in line with body text.
    readonly property int lockSize: 16
    // How wide a problem may be below those buttons.
    readonly property int uprightTextWidth: 160
    readonly property int settingHeight: 44
    readonly property int swatchSize: 32
    readonly property int focusRing: 2
    readonly property int cardHeight: 88
    readonly property int uprightCardWidth: 176
    readonly property int gridRows: 3
    readonly property int maxPanelWidth: 920
    readonly property int panelHeight: 400
    readonly property int uprightPanelHeight: 600
    readonly property int maxSettingsWidth: 640
    readonly property int dialogWidth: 360
    // The screen in the example of an animation, before it is made smaller.
    readonly property int previewWidth: 400
    readonly property int previewHeight: 220

    readonly property int flightMinWidth: 72
    readonly property int flightMinHeight: 36
    readonly property int flightMaxWidth: 420
    readonly property int flightMaxHeight: 160
    // More letters than this fly too close together to see each of them.
    readonly property int mostLetters: 60
    readonly property real scaleEatenLetter: 0.4
    // How much thicker the bar gets while it eats them.
    readonly property int mouthGrowth: 6
    // The desktop's own panels, which the bar keeps clear of.
    readonly property int topPanelHeight: 26
    readonly property int taskbarHeight: 48

    readonly property int keyCapSize: 24
    readonly property int fontKey: 13
    // A paste that comes from the bar shows only its number.
    readonly property int numberCardSize: 48

    // The friends' devices to share a copy with.
    readonly property int shareListWidth: 380

    // The card that shows which device sent a copy. A friend's one also has its name.
    readonly property int arrivalWidth: 72
    readonly property int arrivalNamedWidth: 240
    readonly property int arrivalHeight: 48

    readonly property int durationFast: animated ? 120 : 0
    readonly property int durationPanel: animated ? 220 : 0
    readonly property int durationTabSlide: animated ? 440 : 0
    readonly property int durationFlight: 380
    readonly property int durationLanding: 140
    // Between two letters, and between the first and the last one at most.
    readonly property int durationLetterStep: 30
    readonly property int durationLetters: 600
    readonly property int durationLetterLanding: 80
    // Together no longer than durationLanding, which is what the last letter gets.
    readonly property int durationBite: 50
    readonly property int durationSwallow: 90
    readonly property int durationArrival: 260
    readonly property int durationArrivalShown: 900
    readonly property int durationFlash: 500
    readonly property int durationPulse: 650
    // The end of a drag can be missed, for example on the lock screen.
    readonly property int durationLongestDrag: 60000
    readonly property int durationQuestionDelay: 600
    // Before the example of an animation plays again.
    readonly property int durationPreviewRest: 900
}
