import QtQuick

// Asked at the first start when the firewall keeps the user's other devices out.
BarQuestion {
    required property Firewall firewall

    title: qsTr("Let your other devices reach Clippie?")
    detail: {
        if (firewall.working)
            return qsTr("Waiting for your password…");
        if (firewall.failed)
            return qsTr("The firewall was not changed. Try again, or do it later in the settings.");
        return qsTr("The firewall on this computer blocks them. Opening port %1 needs your password.").arg(firewall.port);
    }
    acceptText: qsTr("Allow")
    declineText: qsTr("Not now")
    onAccepted: firewall.allow()
    onDeclined: firewall.notNow()
}
