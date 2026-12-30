import QtQuick

// Another device asks to become one of the user's, or a friend's. The code guards against
// someone in between who poses as that device.
BarQuestion {
    id: request

    required property DeviceSync devices
    // Keeps the last text while the panel closes.
    property string name: ""
    property string code: ""
    property bool isFriend: false

    function update(): void {
        if (devices.requestName === "")
            return;
        name = devices.requestName;
        code = devices.pairingCode;
        isFriend = devices.pairingFriend;
    }

    title: (isFriend ? qsTr("%1 wants to share copies with you, one by one") : qsTr("%1 wants to sync its clipboard with this device")).arg(name)
    detail: qsTr("Accept only if %1 shows %2 as well.").arg(name).arg(code)
    acceptText: qsTr("Accept")
    declineText: qsTr("Decline")
    onAccepted: devices.acceptRequest()
    onDeclined: devices.declineRequest()
    Component.onCompleted: update()

    Connections {
        target: request.devices
        function onPairingChanged() {
            request.update();
        }
    }
}
