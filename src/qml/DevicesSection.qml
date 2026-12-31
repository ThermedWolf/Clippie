pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// The user's own devices, each with its sync switch, those of friends, and the ones on
// the network that can be added.
SettingsSection {
    id: section

    required property Settings settings
    required property DeviceSync devices
    required property Firewall firewall
    required property Shortcuts shortcuts

    // The device that the user wants to add, until they told whose it is.
    property string adding: ""

    title: qsTr("Your devices")
    Component.onCompleted: {
        firewall.refresh();
        devices.search();
    }

    SettingsText {
        tokens: section.tokens
        Layout.fillWidth: true
        text: section.devices.yours.count > 0 ? qsTr("What you copy appears on these devices by itself, and the other way around.") : qsTr("None yet. Add one that is on your network below.")
        color: section.tokens.textMuted
        font.pixelSize: section.tokens.fontMeta
    }

    RowLayout {
        Layout.fillWidth: true
        visible: section.firewall.blocks
        spacing: section.tokens.spaceExtraLarge

        SettingsText {
            objectName: "firewallText"
            tokens: section.tokens
            Layout.fillWidth: true
            text: {
                if (section.firewall.working)
                    return qsTr("Waiting for your password…");
                return section.firewall.failed ? qsTr("⚠ The firewall was not changed.") : qsTr("⚠ The firewall on this computer blocks your other devices.");
            }
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        ChoiceButton {
            objectName: "firewallAllow"
            tokens: section.tokens
            enabled: !section.firewall.working
            text: qsTr("Allow")
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Let your other devices reach Clippie")
            Accessible.checkable: false
            onClicked: section.firewall.allow()
        }
    }

    Repeater {
        model: section.devices.yours

        delegate: RowLayout {
            id: device

            required property string deviceId
            required property string name
            required property int status
            required property bool sync
            required property bool sharesPrivate
            required property int kind
            required property int barSide
            required property string accent

            objectName: "device-" + name
            Layout.fillWidth: true
            spacing: section.tokens.spaceExtraLarge

            // The picture and the button line up with the switch, not with the text below it.
            DevicePicture {
                objectName: "devicePicture"
                tokens: section.tokens
                kind: device.kind
                barSide: device.barSide
                accent: device.accent
                lit: device.sync && device.status === DeviceList.Connected
                Layout.alignment: Qt.AlignTop
                Layout.topMargin: (section.tokens.settingHeight - height) / 2
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                SettingSwitch {
                    objectName: "deviceSync"
                    tokens: section.tokens
                    text: device.name
                    checked: device.sync
                    Accessible.name: qsTr("Sync with %1").arg(device.name)
                    onToggled: section.devices.setSync(device.deviceId, checked)
                }
                SettingsText {
                    objectName: "deviceStatus"
                    tokens: section.tokens
                    Layout.fillWidth: true
                    text: {
                        if (!device.sync)
                            return qsTr("Sync is turned off");
                        if (device.status === DeviceList.TurnedOffThere)
                            return qsTr("Sync is turned off on that device");
                        return device.status === DeviceList.Connected ? qsTr("Connected") : qsTr("Not connected");
                    }
                    color: section.tokens.textMuted
                    font.pixelSize: section.tokens.fontMeta
                }
                SettingSwitch {
                    objectName: "deviceSharesPrivate"
                    tokens: section.tokens
                    visible: section.settings.sharePrivate
                    enabled: device.sync
                    text: qsTr("Private copies too")
                    checked: device.sharesPrivate
                    Accessible.name: qsTr("Private copies too, for %1").arg(device.name)
                    onToggled: section.devices.setSharesPrivate(device.deviceId, checked)
                }
            }
            RemoveDeviceButton {
                objectName: "deviceRemove"
                Layout.alignment: Qt.AlignTop
                Layout.topMargin: (section.tokens.settingHeight - height) / 2
                tokens: section.tokens
                name: device.name
                onConfirmed: section.devices.remove(device.deviceId)
            }
        }
    }

    SettingSwitch {
        objectName: "sharePrivateSwitch"
        tokens: section.tokens
        visible: section.devices.yours.count > 0
        text: qsTr("Send private copies to your devices")
        checked: section.settings.sharePrivate
        Accessible.description: sharePrivateText.text
        onToggled: section.settings.sharePrivate = checked
    }
    SettingsText {
        id: sharePrivateText
        objectName: "sharePrivateText"
        tokens: section.tokens
        Layout.fillWidth: true
        visible: section.devices.yours.count > 0
        text: qsTr("Passwords and other copies that an app marks as private. The other device never saves them, and clears them from its clipboard after %1 seconds.").arg(30)
        color: section.tokens.textMuted
        font.pixelSize: section.tokens.fontMeta
    }

    SettingSwitch {
        objectName: "shareFilesSwitch"
        tokens: section.tokens
        visible: section.devices.yours.count > 0
        text: qsTr("Send copied files to your devices")
        checked: section.settings.shareFiles
        Accessible.description: shareFilesText.text
        onToggled: section.settings.shareFiles = checked
    }
    SettingsText {
        id: shareFilesText
        objectName: "shareFilesText"
        tokens: section.tokens
        Layout.fillWidth: true
        visible: section.devices.yours.count > 0
        text: qsTr("Up to %1 MB per copy, without folders, and only to devices that are connected. The other device removes them after %2 hours.").arg(100).arg(24)
        color: section.tokens.textMuted
        font.pixelSize: section.tokens.fontMeta
    }

    FriendsDevices {
        objectName: "friendsDevices"
        Layout.topMargin: section.tokens.spaceExtraLarge
        tokens: section.tokens
        devices: section.devices
        shareKeys: section.settings.shareModifiers.map(name => section.shortcuts.keyLabel(name)).join("+")
    }

    SettingsText {
        tokens: section.tokens
        Layout.topMargin: section.tokens.spaceExtraLarge
        text: qsTr("On your network")
        font.pixelSize: section.tokens.fontHeading
        font.weight: Font.DemiBold
    }

    Repeater {
        model: section.devices.nearby

        delegate: ColumnLayout {
            id: found

            required property string deviceId
            required property string name
            required property int kind
            required property int barSide
            required property string accent
            readonly property bool asked: section.devices.askedId === deviceId
            readonly property bool choosing: section.adding === deviceId && !asked

            function add(isFriend: bool): void {
                section.adding = "";
                if (isFriend)
                    section.devices.addFriend(deviceId);
                else
                    section.devices.add(deviceId);
            }

            objectName: "nearby-" + name
            Layout.fillWidth: true
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.minimumHeight: section.tokens.settingHeight
                spacing: section.tokens.spaceExtraLarge

                DevicePicture {
                    objectName: "nearbyPicture"
                    tokens: section.tokens
                    kind: found.kind
                    barSide: found.barSide
                    accent: found.accent
                    lit: accent !== ""
                }
                SettingsText {
                    tokens: section.tokens
                    Layout.fillWidth: true
                    text: found.name
                }
                ChoiceButton {
                    objectName: "nearbyConfirm"
                    tokens: section.tokens
                    visible: found.asked && section.devices.confirming
                    text: qsTr("Yes, add it")
                    Accessible.role: Accessible.Button
                    Accessible.checkable: false
                    onClicked: section.devices.confirmAdding()
                }
                ChoiceButton {
                    objectName: "nearbyAdd"
                    tokens: section.tokens
                    enabled: found.asked || section.devices.askedId === ""
                    text: found.asked || found.choosing ? qsTr("Cancel") : qsTr("Add")
                    Accessible.role: Accessible.Button
                    Accessible.name: found.asked || found.choosing ? text : qsTr("Add %1").arg(found.name)
                    Accessible.checkable: false
                    onClicked: {
                        if (found.asked)
                            section.devices.cancelAdding();
                        else
                            section.adding = found.choosing ? "" : found.deviceId;
                    }
                }
            }
            // A wrong guess would send everything to somebody else, so it has to be told.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.bottomMargin: section.tokens.spaceMedium
                visible: found.choosing
                spacing: section.tokens.spaceMedium

                SettingsText {
                    tokens: section.tokens
                    Layout.fillWidth: true
                    text: qsTr("Whose device is it? Your own gets everything you copy. A friend's gets only what you share with it.")
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: text
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: section.tokens.spaceMedium

                    ChoiceButton {
                        objectName: "nearbyMine"
                        tokens: section.tokens
                        text: qsTr("It is mine")
                        Accessible.role: Accessible.Button
                        Accessible.checkable: false
                        onClicked: found.add(false)
                    }
                    ChoiceButton {
                        objectName: "nearbyFriend"
                        tokens: section.tokens
                        text: qsTr("It is a friend's")
                        Accessible.role: Accessible.Button
                        Accessible.checkable: false
                        onClicked: found.add(true)
                    }
                }
            }
            SettingsText {
                objectName: "nearbyCode"
                tokens: section.tokens
                Layout.fillWidth: true
                visible: found.asked
                text: {
                    if (section.devices.pairingCode === "")
                        return qsTr("Connecting…");
                    const sentence = section.devices.confirming ? qsTr("%1 accepted. Does it really show %2?") : qsTr("Now accept on %1. It should show %2.");
                    const consequence = section.devices.pairingFriend ? qsTr("As a friend's device, it gets only what you share with it.") : qsTr("As one of your own devices, it gets everything you copy.");
                    return sentence.arg(found.name).arg(section.devices.pairingCode) + " " + consequence;
                }
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
        }
    }

    SettingsText {
        tokens: section.tokens
        Layout.fillWidth: true
        visible: section.devices.nearby.count === 0
        text: section.devices.searching ? qsTr("Searching…") : qsTr("No other devices found. Clippie must be running there, on the same network, and firewalls must allow port %1.").arg(section.firewall.port)
        color: section.tokens.textMuted
        font.pixelSize: section.tokens.fontMeta
    }
    SettingsText {
        objectName: "deviceProblem"
        tokens: section.tokens
        Layout.fillWidth: true
        visible: section.devices.problem !== ""
        text: "⚠ " + section.devices.problem
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }
    ChoiceButton {
        objectName: "searchAgain"
        tokens: section.tokens
        enabled: !section.devices.searching && section.devices.askedId === ""
        text: qsTr("Search again")
        Accessible.role: Accessible.Button
        Accessible.checkable: false
        onClicked: section.devices.search()
    }
    SettingSwitch {
        objectName: "discoverableSwitch"
        tokens: section.tokens
        text: qsTr("Let other devices find this one")
        checked: section.settings.discoverable
        onToggled: section.settings.discoverable = checked
    }
}
