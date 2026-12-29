import QtQuick

// A small drawing of a device, with Clippie's bar where that device has it and in its
// color. A phone always shows it at the top. The bar is grey while the device is away.
// An unknown kind is only a screen.
Item {
    id: picture

    required property Tokens tokens
    required property int kind
    property bool lit: false
    // The edge of that device's screen its bar is on.
    property int barSide: Qt.TopEdge
    // The color of that device's lit bar, or empty when it did not tell: an older Clippie.
    property string accent: ""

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

    Dock {
        id: place
        tokens: picture.tokens
        side: picture.isPhone ? Qt.TopEdge : picture.barSide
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

            readonly property int length: picture.isPhone ? 6 : 12
            readonly property int thickness: 3

            x: place.placeX(parent.width, width, 4)
            y: place.placeY(parent.height, height, 4)
            width: place.upright ? thickness : length
            height: place.upright ? length : thickness
            radius: thickness / 2
            color: picture.lit ? picture.accent || picture.tokens.accent : picture.tokens.border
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
