import QtQuick

// A light in the highlight color that goes back and forth over the resting bar while the user drags
// over text, to show that letting go copies it.
Rectangle {
    id: pulse

    required property Tokens tokens
    required property Dock dock
    // Half of it leaves the bar at both ends, so its bright middle reaches them.
    property real along: -tokens.pulseLength / 2

    x: dock.upright ? 0 : along
    y: dock.upright ? along : 0
    width: dock.upright ? dock.thickness : tokens.pulseLength
    height: dock.upright ? tokens.pulseLength : dock.thickness
    radius: dock.thickness / 2
    gradient: Gradient {
        orientation: pulse.dock.upright ? Gradient.Vertical : Gradient.Horizontal

        GradientStop {
            position: 0
            color: Qt.alpha(pulse.tokens.accent, 0)
        }
        GradientStop {
            position: 0.5
            color: pulse.tokens.accent
        }
        GradientStop {
            position: 1
            color: Qt.alpha(pulse.tokens.accent, 0)
        }
    }

    SequentialAnimation on along {
        running: pulse.visible
        loops: Animation.Infinite

        NumberAnimation {
            from: -pulse.tokens.pulseLength / 2
            to: pulse.tokens.stripActiveLength - pulse.tokens.pulseLength / 2
            duration: pulse.tokens.durationPulse
            easing.type: Easing.InOutSine
        }
        NumberAnimation {
            from: pulse.tokens.stripActiveLength - pulse.tokens.pulseLength / 2
            to: -pulse.tokens.pulseLength / 2
            duration: pulse.tokens.durationPulse
            easing.type: Easing.InOutSine
        }
    }
}
