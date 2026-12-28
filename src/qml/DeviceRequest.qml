import QtQuick

// Another device asks to become one of the user's. The code guards against
// someone in between who poses as that device.
Item {
    id: request

    required property Tokens tokens
    required property DeviceSync devices
    // Keeps the last text while the panel closes.
    property string name: ""
    property string code: ""

    function update(): void {
        if (devices.requestName === "")
            return;
        name = devices.requestName;
        code = devices.pairingCode;
    }

    implicitWidth: content.implicitWidth + 2 * tokens.spaceExtraLarge
    implicitHeight: content.implicitHeight + 2 * tokens.spaceExtraLarge
    Component.onCompleted: update()

    Connections {
        target: request.devices
        function onPairingChanged() {
            request.update();
        }
    }

    Column {
        id: content
        anchors.centerIn: parent
        spacing: request.tokens.spaceMedium

        SettingsText {
            objectName: "requestText"
            tokens: request.tokens
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("%1 wants to sync its clipboard with this device").arg(request.name)
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        SettingsText {
            objectName: "requestCode"
            tokens: request.tokens
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Accept only if %1 shows %2 as well.").arg(request.name).arg(request.code)
            color: request.tokens.textMuted
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: request.tokens.spaceMedium

            BarButton {
                objectName: "acceptButton"
                tokens: request.tokens
                primary: true
                text: qsTr("Accept")
                onClicked: request.devices.acceptRequest()
            }
            BarButton {
                objectName: "declineButton"
                tokens: request.tokens
                text: qsTr("Decline")
                onClicked: request.devices.declineRequest()
            }
        }
    }
}
