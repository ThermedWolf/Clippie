import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// One on/off setting. The whole row is the target and it takes effect at once.
T.Switch {
    id: control

    required property Tokens tokens

    Layout.fillWidth: true
    implicitHeight: tokens.settingHeight
    implicitWidth: label.implicitWidth + indicator.implicitWidth + tokens.spaceExtraLarge
    opacity: enabled ? 1 : 0.5
    Accessible.name: text

    contentItem: SettingsText {
        id: label
        tokens: control.tokens
        rightPadding: control.indicator.width + control.tokens.spaceExtraLarge
        verticalAlignment: Text.AlignVCenter
        text: control.text
    }

    indicator: Rectangle {
        implicitWidth: 44
        implicitHeight: 24
        x: control.width - width
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        radius: height / 2
        color: control.checked ? control.tokens.accent : control.tokens.cardHover
        border.width: control.checked ? 0 : 1
        border.color: control.tokens.textMuted

        Rectangle {
            x: control.checked ? parent.width - width - 4 : 4
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            radius: 8
            color: control.checked ? control.tokens.accentText : control.tokens.text

            Behavior on x {
                NumberAnimation {
                    duration: control.tokens.durationFast
                }
            }
        }
    }

    background: Rectangle {
        radius: control.tokens.radiusCard
        color: "transparent"
        border.width: control.visualFocus ? control.tokens.focusRing : 0
        border.color: control.tokens.accent
        anchors.fill: parent
        anchors.leftMargin: -control.tokens.spaceMedium
        anchors.rightMargin: -control.tokens.spaceMedium
    }
}
