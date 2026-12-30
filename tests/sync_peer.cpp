// The desktop's DeviceSync without a desktop, for the tests of the Android app.
// It takes one command per line and reports what happens the same way. Texts are
// hexadecimal, so they can hold line breaks.
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QSocketNotifier>
#include <QTemporaryDir>
#include <QTextStream>
#include <iostream>
#include <string>

#include "bar_side.h"
#include "clip_files.h"
#include "clip_image.h"
#include "device_sync.h"

namespace {

QString fromHex(const QString &hex) {
    return QString::fromUtf8(QByteArray::fromHex(hex.toLatin1()));
}

// Of a file whose name is hexadecimal.
QByteArray contentOf(const QString &path) {
    QFile file(fromHex(path));
    if (!file.open(QIODevice::ReadOnly))
        qFatal("cannot read the file");
    return file.readAll();
}

QString toHex(const QString &text) {
    return QString::fromLatin1(text.toUtf8().toHex());
}

void report(const QStringList &words) {
    QTextStream(stdout) << words.join(u' ') << Qt::endl;
}

void reportState(DeviceSync &sync) {
    const DeviceList &yours = *sync.yours();
    const QString status = yours.count() ? yours.data(yours.index(0), DeviceList::StatusRole).toString() : QStringLiteral("-");
    const QString code = sync.pairingCode().isEmpty() ? QStringLiteral("-") : QString(sync.pairingCode()).remove(u' ');
    const QString question = !sync.requestName().isEmpty() ? (sync.pairingFriend() ? QStringLiteral("asked-friend") : QStringLiteral("asked"))
                           : sync.confirming()             ? QStringLiteral("confirming")
                                                           : QStringLiteral("-");
    const auto kind = yours.count() ? yours.data(yours.index(0), DeviceList::KindRole).value<DeviceKind::Kind>() : DeviceKind::Unknown;
    const auto side = yours.count() ? yours.data(yours.index(0), DeviceList::BarSideRole).value<Qt::Edge>() : Qt::TopEdge;
    const QString accent = yours.count() ? yours.data(yours.index(0), DeviceList::AccentRole).toString() : QString();
    report({"state", question, code, status, DeviceKind::nameOf(kind), BarSide::nameOf(side), accent});
}

void reportFriend(DeviceSync &sync) {
    const DeviceList &friends = *sync.friends();
    report({"friend", friends.count() ? friends.data(friends.index(0), DeviceList::StatusRole).toString() : QStringLiteral("-")});
}

void obey(DeviceSync &sync, const QStringList &words) {
    const QString command = words.value(0), first = words.value(1);
    if (command == "found")
        sync.deviceFound({first, QStringLiteral("Phone"), QHostAddress::LocalHost, quint16(words.value(2).toUInt())});
    else if (command == "add")
        sync.add(first);
    else if (command == "befriend")
        sync.addFriend(first);
    else if (command == "accept")
        sync.acceptRequest();
    else if (command == "decline")
        sync.declineRequest();
    else if (command == "confirm")
        sync.confirmAdding();
    else if (command == "share")
        sync.share(fromHex(first));
    else if (command == "image")
        sync.shareImage(contentOf(first));
    else if (command == "files")
        sync.shareFiles({.paths = {fromHex(first), fromHex(words.value(2))}, .size = 0});
    else if (command == "private")
        sync.sharePrivate(fromHex(first));
    else if (command == "send")
        sync.sendTo(first, fromHex(words.value(2)));
    else if (command == "sendimage")
        sync.sendImageTo(first, contentOf(words.value(2)));
    else if (command == "sendprivate")
        sync.sendPrivateTo(first, fromHex(words.value(2)));
    else if (command == "sync")
        sync.setSync(first, words.value(2) == "on");
    else if (command == "bar")
        sync.setBarSide(BarSide::fromName(first));
    else if (command == "color")
        sync.setAccent(first);
    else if (command == "remove")
        sync.remove(first);
    else
        qFatal("unknown command");
}

} // namespace

int main(int argc, char *argv[]) {
    std::ios::sync_with_stdio(false); // Or in_avail() does not know what is waiting.
    QCoreApplication app(argc, argv);
    const QTemporaryDir folder;
    DeviceSync sync({folder.path(), QStringLiteral("Desktop"), 0, false, DeviceKind::Laptop});
    sync.setDiscoverable(true);
    QObject::connect(&sync, &DeviceSync::copyReceived, &app, [](const QString &text, bool late) {
        report({late ? "late" : "copy", QString::fromLatin1(text.toUtf8().toHex())});
    });
    QObject::connect(&sync, &DeviceSync::privateCopyReceived, &app,
                     [](const QString &text) { report({"private", QString::fromLatin1(text.toUtf8().toHex())}); });
    QObject::connect(&sync, &DeviceSync::imageReceived, &app, [](const ClipImage &image, bool late) {
        report({"image", QString::fromLatin1(QCryptographicHash::hash(image.png, QCryptographicHash::Sha256).toHex()), late ? "late" : "new"});
    });
    QObject::connect(&sync, &DeviceSync::filesReceived, &app, [](const ClipFiles &files) {
        for (const QString &path : files.paths)
            report({"file", toHex(path)});
    });
    QObject::connect(&sync, &DeviceSync::pairingChanged, &app, [&] { reportState(sync); });
    QObject::connect(sync.yours(), &QAbstractItemModel::dataChanged, &app, [&] { reportState(sync); });
    QObject::connect(sync.yours(), &DeviceList::countChanged, &app, [&] { reportState(sync); });

    QObject::connect(sync.friends(), &QAbstractItemModel::dataChanged, &app, [&] { reportFriend(sync); });
    QObject::connect(sync.friends(), &DeviceList::countChanged, &app, [&] { reportFriend(sync); });

    QSocketNotifier input(0, QSocketNotifier::Read);
    QObject::connect(&input, &QSocketNotifier::activated, &app, [&] {
        // Several lines can arrive at once, and that is only announced once.
        do {
            std::string line;
            if (!std::getline(std::cin, line)) {
                app.quit();
                return;
            }
            obey(sync, QString::fromStdString(line).split(u' '));
        } while (std::cin.rdbuf()->in_avail() > 0);
    });
    report({"ready", sync.id(), QString::number(sync.port())});
    return app.exec();
}
