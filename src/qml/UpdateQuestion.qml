import QtQuick

// Asked at the start when there is a newer Clippie. It stays while that is downloaded and installed.
BarQuestion {
    required property Updater updater

    busy: updater.state === Updater.Downloading
    title: qsTr("Clippie %1 is available").arg(updater.version)
    detail: {
        switch (updater.state) {
        case Updater.Downloading:
            return qsTr("Downloading… %1%").arg(updater.percent);
        case Updater.Installing:
            return qsTr("Installing… Your system may ask for your password.");
        case Updater.Failed:
            return qsTr("The update was not installed. Try again, or do it at the next start.");
        case Updater.SystemTooOld:
            return qsTr("Your system needs its own updates first. Install those, then try again.");
        default:
            return qsTr("Download and install it now? Clippie then starts again by itself.");
        }
    }
    acceptText: updater.state === Updater.Failed || updater.state === Updater.SystemTooOld ? qsTr("Try again") : qsTr("Update")
    declineText: updater.state === Updater.Downloading ? qsTr("Cancel") : qsTr("Not now")
    onAccepted: updater.accept()
    onDeclined: updater.decline()
}
