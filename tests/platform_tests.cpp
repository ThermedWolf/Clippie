#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

#include "clipboard_monitor.h"
#include "hyprland_shortcuts.h"
#include "single_instance.h"

using Owner = HyprlandShortcuts::Owner;

class PlatformTests : public QObject {
    Q_OBJECT

private:
    // A stand-in hyprctl that logs its arguments and prints `binds`.
    static QString fakeHyprctl(const QTemporaryDir &directory, const QByteArray &binds) {
        const QString path = directory.filePath("hyprctl");
        QFile script(path);
        if (!script.open(QIODevice::WriteOnly))
            return {};
        script.write("#!/bin/sh\necho \"$@\" >> '" + directory.filePath("log").toUtf8() + "'\n"
                     "[ \"$1\" = -j ] && echo '" + binds + "'\nexit 0\n");
        script.close();
        script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return path;
    }

    static QByteArray logOf(const QTemporaryDir &directory) {
        QFile log(directory.filePath("log"));
        return log.open(QIODevice::ReadOnly) ? log.readAll() : QByteArray();
    }

private slots:
    void keepsOrdinaryText() {
        QMimeData data;
        data.setText(" hello\n");
        QCOMPARE(ClipboardMonitor::textToKeep(&data), std::optional<QString>(" hello\n"));
    }

    void ignoresPasswordsBlankAndOversizedText() {
        QMimeData password;
        password.setText("hunter2");
        password.setData("x-kde-passwordManagerHint", "secret");
        QVERIFY(!ClipboardMonitor::textToKeep(&password));

        QMimeData blank;
        blank.setText(" \n\t");
        QVERIFY(!ClipboardMonitor::textToKeep(&blank));

        QMimeData oversized;
        oversized.setText(QString(ClipboardMonitor::MaxTextLength + 1, 'x'));
        QVERIFY(!ClipboardMonitor::textToKeep(&oversized));

        QMimeData image;
        image.setData("image/png", "png");
        QVERIFY(!ClipboardMonitor::textToKeep(&image));
        QVERIFY(!ClipboardMonitor::textToKeep(nullptr));
    }

    void recognisesWhoOwnsTheShortcut() {
        const auto owner = &HyprlandShortcuts::historyShortcutOwner;
        QCOMPARE(owner("[]"), Owner::Nobody);
        QCOMPARE(owner("not json"), Owner::Nobody);
        QCOMPARE(owner(R"([{"modmask":68,"key":"V","description":"Other"}])"), Owner::Nobody);
        QCOMPARE(owner(R"([{"modmask":12,"key":"V","submap":"resize","description":"Other"}])"), Owner::Nobody);
        QCOMPARE(owner(R"([{"modmask":12,"key":"v","description":"Other"}])"), Owner::SomeoneElse);
        QCOMPARE(owner(R"([{"modmask":12,"key":"V","description":"Clippie: clipboard history"}])"), Owner::Clippie);
    }

    void bindsOnConnectAndAfterEveryReload() {
        QTemporaryDir directory;
        QLocalServer hyprland;
        QVERIFY(hyprland.listen(directory.filePath("events")));
        HyprlandShortcuts shortcuts(fakeHyprctl(directory, "[]"), hyprland.fullServerName());
        QSignalSpy requested(&shortcuts, &HyprlandShortcuts::historyRequested);
        QTRY_COMPARE(logOf(directory).count("eval hl.bind"), 1);

        QVERIFY(hyprland.hasPendingConnections() || hyprland.waitForNewConnection(1000));
        QLocalSocket *events = hyprland.nextPendingConnection();
        events->write("workspace>>2\ncustom>>clippie:history\ncustom>>other\nconfigreloaded>>\n");
        events->flush();
        QTRY_COMPARE(logOf(directory).count("eval hl.bind"), 2);
        QCOMPARE(requested.count(), 1);
        QVERIFY(shortcuts.problem().isEmpty());
    }

    void leavesSomeoneElsesShortcutAlone() {
        QTemporaryDir directory;
        QLocalServer hyprland;
        QVERIFY(hyprland.listen(directory.filePath("events")));
        {
            HyprlandShortcuts shortcuts(fakeHyprctl(directory, R"([{"modmask":12,"key":"V","description":"Mine"}])"),
                                        hyprland.fullServerName());
            QTRY_VERIFY(!shortcuts.problem().isEmpty());
        }
        QTest::qWait(50);
        QVERIFY(!logOf(directory).contains("bind("));
    }

    void secondLaunchHandsOverItsCommand() {
        QTemporaryDir directory;
        const QString socket = directory.filePath("clippie.sock");
        QVERIFY(!SingleInstance::sendToRunning(socket, "history"));
        SingleInstance instance(socket);
        QVERIFY(instance.listen());
        QSignalSpy received(&instance, &SingleInstance::commandReceived);
        QVERIFY(SingleInstance::sendToRunning(socket, "history"));
        QTRY_COMPARE(received.count(), 1);
        QCOMPARE(received.at(0).at(0).toByteArray(), QByteArray("history"));
    }
};

QTEST_MAIN(PlatformTests)
#include "platform_tests.moc"
