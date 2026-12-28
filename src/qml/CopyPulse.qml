import QtQuick

// A green light that goes back and forth over the resting bar while the user drags
// over text, to show that letting go copies it.
Rectangle {
    id: pulse

    required property Tokens tokens

    width: tokens.pulseWidth
    height: tokens.stripHeight
    radius: tokens.radiusStrip
    gradient: Gradient {
        orientation: Gradient.Horizontal

        GradientStop {
            position: 0
            color: Qt.alpha(pulse.tokens.copying, 0)
        }
        GradientStop {
            position: 0.5
            color: pulse.tokens.copying
        }
        GradientStop {
            position: 1
            color: Qt.alpha(pulse.tokens.copying, 0)
        }
    }

    SequentialAnimation on x {
        running: pulse.visible
        loops: Animation.Infinite

        // Half of it leaves the bar at both ends, so its bright middle reaches them.
        NumberAnimation {
            from: -pulse.width / 2
            to: pulse.tokens.stripActiveWidth - pulse.width / 2
            duration: pulse.tokens.durationPulse
            easing.type: Easing.InOutSine
        }
        NumberAnimation {
            from: pulse.tokens.stripActiveWidth - pulse.width / 2
            to: -pulse.width / 2
            duration: pulse.tokens.durationPulse
            easing.type: Easing.InOutSine
        }
    }
}
