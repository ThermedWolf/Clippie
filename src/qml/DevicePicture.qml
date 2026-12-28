import QtQuick

// A small drawing of a device with Clippie's bar at the top of its screen. The bar
// is lit while the device is connected. An unknown kind is only a screen.
Item {
    id: picture

    required property Tokens tokens
    required property int kind
    property bool lit: false

    readonly property bool isPhone: kind === DeviceKind.Phone
    readonly property bool isLaptop: kind === DeviceKind.Laptop
    readonly property bool isDesktop: kind === DeviceKind.Desktop

    implicitWidth: 40
    implicitHeight: 32
    Accessible.role: Accessible.Graphic
    Accessible.name: {
        if (isPhone)
            return qsTr("Phone");
        if (isLaptop)
            return qsTr("Laptop");
        return isDesktop ? qsTr("Desktop computer") : qsTr("Device");
    }

    Rectangle {
        id: screen
        width: picture.isPhone ? 18 : picture.isLaptop ? 32 : 38
        height: picture.isPhone ? 32 : picture.isLaptop ? 22 : 24
        x: (picture.width - width) / 2
        y: picture.isLaptop ? 3 : picture.isDesktop ? 0 : (picture.height - height) / 2
        radius: picture.isPhone ? 5 : 3
        color: picture.tokens.card
        border.width: 2
        border.color: picture.tokens.textMuted

        Rectangle {
            objectName: "pictureBar"
            anchors.horizontalCenter: parent.horizontalCenter
            y: 4
            width: picture.isPhone ? 6 : 12
            height: 3
            radius: height / 2
            color: picture.lit ? picture.tokens.accent : picture.tokens.border
        }
    }
    // The neck of a monitor.
    Rectangle {
        visible: picture.isDesktop
        anchors.top: screen.bottom
        anchors.horizontalCenter: screen.horizontalCenter
        width: 4
        height: 6
        color: picture.tokens.textMuted
    }
    // The foot of a monitor, or the keyboard of a laptop.
    Rectangle {
        visible: picture.isDesktop || picture.isLaptop
        anchors.horizontalCenter: screen.horizontalCenter
        y: picture.isLaptop ? 26 : 30
        width: picture.isLaptop ? 40 : 16
        height: picture.isLaptop ? 3 : 2
        radius: height / 2
        color: picture.tokens.textMuted
    }
}
