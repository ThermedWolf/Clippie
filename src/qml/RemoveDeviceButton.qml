import QtQuick

// Removes a device. It asks once more in place, since adding it again needs both devices.
ChoiceButton {
    id: button

    required property string name
    property bool sure: false

    signal confirmed

    text: sure ? qsTr("Really remove?") : qsTr("Remove")
    Accessible.role: Accessible.Button
    Accessible.name: sure ? text : qsTr("Remove %1").arg(name)
    Accessible.checkable: false
    onActiveFocusChanged: if (!activeFocus)
        sure = false
    onClicked: {
        if (sure)
            confirmed();
        else
            sure = true;
    }
}
