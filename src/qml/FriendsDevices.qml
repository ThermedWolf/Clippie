pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// Devices of other people. They get only the copies the user shares with them.
ColumnLayout {
    id: friends

    required property Tokens tokens
    required property DeviceSync devices
    // The keys that share a copy: "Ctrl+Alt+Shift".
    required property string shareKeys

    Layout.fillWidth: true
    spacing: tokens.spaceMedium

    SettingsText {
        tokens: friends.tokens
        text: qsTr("Friends' devices")
        font.pixelSize: friends.tokens.fontHeading
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }
    SettingsText {
        objectName: "friendsText"
        tokens: friends.tokens
        Layout.fillWidth: true
        text: friends.devices.friends.count > 0 ? qsTr("These get only what you share with them. Hold %1 and press the number of a copy, then pick the device.").arg(friends.shareKeys) : qsTr("None yet. A device of someone else gets only the copies you choose to share with it. Add one that is on your network below.")
        color: friends.tokens.textMuted
        font.pixelSize: friends.tokens.fontMeta
    }

    Repeater {
        model: friends.devices.friends

        delegate: RowLayout {
            id: device

            required property string deviceId
            required property string name
            required property int status
            required property int kind
            required property int barSide
            required property string accent
            readonly property bool connected: status === DeviceList.Connected

            objectName: "friend-" + name
            Layout.fillWidth: true
            Layout.minimumHeight: friends.tokens.settingHeight
            spacing: friends.tokens.spaceExtraLarge

            DevicePicture {
                tokens: friends.tokens
                kind: device.kind
                barSide: device.barSide
                accent: device.accent
                lit: device.connected
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                SettingsText {
                    tokens: friends.tokens
                    Layout.fillWidth: true
                    text: device.name
                }
                SettingsText {
                    objectName: "friendStatus"
                    tokens: friends.tokens
                    text: device.connected ? qsTr("Connected") : qsTr("Not connected")
                    color: friends.tokens.textMuted
                    font.pixelSize: friends.tokens.fontMeta
                }
            }
            RemoveDeviceButton {
                objectName: "friendRemove"
                tokens: friends.tokens
                name: device.name
                onConfirmed: friends.devices.remove(device.deviceId)
            }
        }
    }
}
