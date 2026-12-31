pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T

// One copy on the left, and on the right the friends' devices it can go to, each with the
// number that sends it there.
Item {
    id: view

    required property Tokens tokens
    required property SharePicker picker
    // What the window can hold.
    required property size room
    required property bool showsPrivateLength

    readonly property var copy: picker.copy
    // Those after it have no key.
    readonly property int digits: 9
    readonly property int listWidth: Math.min(tokens.shareListWidth, room.width - tokens.uprightCardWidth - 2 * tokens.spaceLarge - tokens.spaceExtraLarge)
    readonly property int listHeight: Math.min(devices.contentHeight, room.height - heading.height - hint.height - 4 * tokens.spaceLarge)

    implicitWidth: card.width + listWidth + 2 * tokens.spaceLarge + tokens.spaceExtraLarge
    implicitHeight: body.height + hint.height + 3 * tokens.spaceLarge
    // The copy stays in memory only as long as somebody sees it.
    onVisibleChanged: if (!visible)
        picker.stop()

    Item {
        id: body
        x: view.tokens.spaceLarge
        y: view.tokens.spaceLarge
        width: view.width - 2 * view.tokens.spaceLarge
        height: Math.max(view.tokens.cardHeight, heading.height + view.tokens.spaceMedium + view.listHeight)

        HintCard {
            id: card
            objectName: "shareCard"
            tokens: view.tokens
            width: view.tokens.uprightCardWidth
            height: parent.height
            number: view.picker.number
            preview: view.copy.preview ?? ""
            isPrivate: view.copy.isPrivate ?? false
            privateLength: view.showsPrivateLength ? view.copy.privateLength ?? 0 : 0
            copiedAt: view.copy.copiedAt ?? new Date(0)
            image: view.copy.image ?? ""
            imageSize: view.copy.imageSize ?? Qt.size(0, 0)
            fileCount: view.copy.fileCount ?? 0
            fileSize: view.copy.fileSize ?? -1
        }
        SettingsText {
            id: heading
            tokens: view.tokens
            anchors.left: devices.left
            text: qsTr("Share with")
            font.weight: Font.DemiBold
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        ListView {
            id: devices
            objectName: "shareDevices"
            anchors {
                left: card.right
                leftMargin: view.tokens.spaceExtraLarge
                top: heading.bottom
                topMargin: view.tokens.spaceMedium
            }
            width: view.listWidth
            height: view.listHeight
            spacing: view.tokens.spaceSmall
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: view.picker.devices
            currentIndex: view.picker.selected
            highlightMoveDuration: view.tokens.durationFast

            delegate: T.AbstractButton {
                id: device

                required property int index
                required property string name
                required property int status
                required property int kind
                required property int barSide
                required property string accent
                readonly property bool connected: status === DeviceList.Connected
                readonly property bool selected: ListView.isCurrentItem
                readonly property bool sent: view.picker.sentTo === index

                objectName: "share-" + name
                width: ListView.view.width
                height: view.tokens.settingHeight
                enabled: connected || view.picker.canWait && status !== DeviceList.Gone
                focusPolicy: Qt.NoFocus // The window has the keys.
                Accessible.name: name + ", " + answer.text
                onClicked: view.picker.sendTo(index)

                background: Rectangle {
                    radius: view.tokens.radiusCard
                    color: device.hovered ? view.tokens.cardHover : view.tokens.card
                    border.width: device.selected ? view.tokens.focusRing : 1
                    border.color: device.selected ? view.tokens.accent : view.tokens.border
                }
                contentItem: Item {
                    KeyCap {
                        id: cap
                        x: view.tokens.spaceMedium
                        anchors.verticalCenter: parent.verticalCenter
                        opacity: device.index < view.digits ? 1 : 0
                        tokens: view.tokens
                        text: device.index + 1
                    }
                    DevicePicture {
                        id: picture
                        anchors {
                            left: cap.right
                            leftMargin: view.tokens.spaceMedium
                            verticalCenter: parent.verticalCenter
                        }
                        tokens: view.tokens
                        kind: device.kind
                        barSide: device.barSide
                        accent: device.accent
                        lit: device.connected
                    }
                    SettingsText {
                        id: answer
                        objectName: "shareState"
                        anchors {
                            right: parent.right
                            rightMargin: view.tokens.spaceLarge
                            verticalCenter: parent.verticalCenter
                        }
                        tokens: view.tokens
                        text: {
                            if (device.sent)
                                return device.connected ? qsTr("Sent") : qsTr("Sent once it is back");
                            if (device.connected)
                                return "";
                            if (device.status === DeviceList.Gone)
                                return qsTr("Removed");
                            return view.picker.canWait ? qsTr("Away: gets it later") : qsTr("Away: cannot get this");
                        }
                        color: device.sent ? view.tokens.text : view.tokens.textMuted
                        font.pixelSize: view.tokens.fontMeta
                        font.weight: device.sent ? Font.DemiBold : Font.Normal
                    }
                    SettingsText {
                        anchors {
                            left: picture.right
                            leftMargin: view.tokens.spaceMedium
                            right: answer.left
                            rightMargin: view.tokens.spaceMedium
                            verticalCenter: parent.verticalCenter
                        }
                        tokens: view.tokens
                        text: device.name
                        opacity: device.enabled ? 1 : 0.5
                        wrapMode: Text.NoWrap
                        elide: Text.ElideRight
                    }
                }
                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }
            }
        }
    }

    SettingsText {
        id: hint
        anchors {
            horizontalCenter: parent.horizontalCenter
            bottom: parent.bottom
            bottomMargin: view.tokens.spaceLarge
        }
        tokens: view.tokens
        text: [qsTr("Number or Enter: send"), qsTr("Arrows: select"), qsTr("Esc: close")].join("    ")
        color: view.tokens.textMuted
        font.pixelSize: view.tokens.fontMeta
    }
}
