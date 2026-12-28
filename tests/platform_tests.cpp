#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

#include "autostart.h"
#include "clipboard_monitor.h"
#include "hyprland_shortcuts.h"
#include "single_instance.h"
#include "text_paster.h"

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

    void findsKeysUsedByOthers() {
        const auto taken = [](const QByteArray &binds, const QStringList &modifiers = {"CTRL", "ALT"}) {
            return HyprlandShortcuts::takenKeys(binds, modifiers, "V");
        };
        QCOMPARE(taken("not json"), QStringList());
        QCOMPARE(taken(R"([{"modmask":68,"key":"V","description":"Other"}])"), QStringList());
        QCOMPARE(taken(R"([{"modmask":68,"key":"V","description":"Other"}])", {"SUPER", "CTRL"}), QStringList("V"));
        QCOMPARE(taken(R"([{"modmask":12,"key":"DELETE","description":"Other"}])"), QStringList());
        QCOMPARE(taken(R"([{"modmask":12,"key":"V","submap":"resize","description":"Other"}])"), QStringList());
        QCOMPARE(taken(R"([{"modmask":12,"key":"V","description":"Clippie: clipboard history"}])"), QStringList());
        QCOMPARE(taken(R"([{"modmask":12,"key":"v"},{"modmask":12,"key":"","keycode":12},{"modmask":12,"key":"mouse:272"}])"),
                 QStringList({"V", "3", "mouse:272"}));
    }

    void addsShortcutsOnConnectReloadAndChange() {
        QTemporaryDir directory;
        QLocalServer hyprland;
        QVERIFY(hyprland.listen(directory.filePath("events")));
        HyprlandShortcuts shortcuts(fakeHyprctl(directory, R"([{"modmask":12,"key":"3","description":"Mine"}])"),
                                    hyprland.fullServerName());
        shortcuts.setKeys({"CTRL", "ALT"}, "V");
        QTRY_VERIFY(logOf(directory).contains(
            R"(clippie.start({ modifiers = { "CTRL", "ALT" }, history = "V", taken = { ["3"] = true, } }))"));
        QTRY_VERIFY(shortcuts.problem().contains("Ctrl+Alt+3"));

        QVERIFY(hyprland.hasPendingConnections() || hyprland.waitForNewConnection(1000));
        QLocalSocket *events = hyprland.nextPendingConnection();
        const auto before = logOf(directory).count("clippie.start({");
        events->write("configreloaded>>\n");
        events->flush();
        QTRY_COMPARE(logOf(directory).count("clippie.start({"), before + 1);

        // Changes made faster than Hyprland answers still end on the last one.
        shortcuts.setKeys({"SUPER", "ALT"}, "V");
        shortcuts.setKeys({"SUPER", "ALT"}, "B");
        QTRY_VERIFY(logOf(directory).trimmed().endsWith(
            R"(clippie.start({ modifiers = { "SUPER", "ALT" }, history = "B", taken = { } }))"));
        QTRY_COMPARE(shortcuts.problem(), QString());
    }

    void reportsShortcutsAndDrags() {
        QTemporaryDir directory;
        QLocalServer hyprland;
        QVERIFY(hyprland.listen(directory.filePath("events")));
        HyprlandShortcuts shortcuts(fakeHyprctl(directory, "[]"), hyprland.fullServerName());
        QSignalSpy history(&shortcuts, &HyprlandShortcuts::historyRequested);
        QSignalSpy paste(&shortcuts, &HyprlandShortcuts::pasteRequested);
        QSignalSpy started(&shortcuts, &HyprlandShortcuts::dragStarted);
        QSignalSpy finished(&shortcuts, &HyprlandShortcuts::dragFinished);
        QVERIFY(hyprland.hasPendingConnections() || hyprland.waitForNewConnection(1000));
        QLocalSocket *events = hyprland.nextPendingConnection();
        events->write("workspace>>2\ncustom>>clippie:history\ncustom>>other:history\ncustom>>clippie:paste 2\n"
                      "custom>>clippie:paste 0\ncustom>>clippie:paste 10\ncustom>>clippie:paste\n"
                      "custom>>clippie:drag-start\ncustom>>clippie:drag-end 300 200 100 180\n");
        events->flush();
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(history.count(), 1);
        QCOMPARE(paste.count(), 1);
        QCOMPARE(paste.at(0).at(0).toInt(), 1);
        QCOMPARE(started.count(), 1);
        const QRect area = finished.at(0).at(0).toRect();
        QVERIFY(area.contains(200, 190));
        QVERIFY(area.width() >= 199 && area.height() >= 19);
    }

    void choosesHowToPaste() {
        using Method = TextPaster::Method;
        const QByteArray editor = R"({"address":"0x1","class":"firefox","tags":[]})";
        const QByteArray tagged = R"({"address":"0x1","class":"x","tags":["terminal*"]})";
        const QByteArray named = R"({"address":"0x1","class":"com.mitchellh.ghostty"})";
        QCOMPARE(TextPaster::methodFor("hi", "{}"), Method::None);
        QCOMPARE(TextPaster::methodFor("hi", "Invalid"), Method::None);
        QCOMPARE(TextPaster::methodFor("héllo 😀", editor), Method::Type);
        QCOMPARE(TextPaster::methodFor("ls\n", editor), Method::Paste);
        QCOMPARE(TextPaster::methodFor("a\tb", editor), Method::Paste);
        QCOMPARE(TextPaster::methodFor(QString("a") + QChar::LineSeparator + "b", editor), Method::Paste);
        QCOMPARE(TextPaster::methodFor(QString(TextPaster::MaxTypedLength + 1, 'x'), editor), Method::Paste);
        QCOMPARE(TextPaster::methodFor("ls", tagged), Method::PasteInTerminal);
        QCOMPARE(TextPaster::methodFor("ls", named), Method::PasteInTerminal);
    }

    void typingNeverTakesLong() {
        QCOMPARE(TextPaster::typingDelay(1), 12);
        for (int length = 1; length <= TextPaster::MaxTypedLength; ++length)
            QVERIFY(TextPaster::typingDelay(length) >= 1 && TextPaster::typingDelay(length) * length <= 700);
    }

    void typesOverStdinInOrder() {
        QTemporaryDir directory;
        QTemporaryDir typed;
        const QString wtype = typed.filePath("wtype");
        QFile script(wtype);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\necho \"$@\" >> '" + typed.filePath("arguments").toUtf8() + "'\ncat >> '"
                     + typed.filePath("log").toUtf8() + "'\n");
        script.close();
        script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        ClipboardMonitor clipboard;
        TextPaster paster(clipboard, fakeHyprctl(directory, R"({"address":"0x1","class":"firefox"})"), wtype);
        paster.paste("one ");
        paster.paste("two");
        QVERIFY(paster.busy());
        QTRY_VERIFY(!paster.busy());
        QCOMPARE(logOf(typed), QByteArray("one two"));
        QFile arguments(typed.filePath("arguments"));
        QVERIFY(arguments.open(QIODevice::ReadOnly));
        QVERIFY(!arguments.readAll().contains("one")); // Visible to other users.
        QCOMPARE(paster.problem(), QString());
    }

    void pastesShortTextAtOnceWithoutTheAnimation() {
        QTemporaryDir directory;
        ClipboardMonitor clipboard;
        TextPaster paster(clipboard, fakeHyprctl(directory, R"({"address":"0x1","class":"firefox"})"), "/bin/false");
        paster.setTypingAnimated(false);
        paster.paste("short");
        QTRY_VERIFY(!paster.busy());
        QCOMPARE(paster.problem(), QString()); // /bin/false would have failed.
        QVERIFY(logOf(directory).contains("send_key_state"));
    }

    void autostartWritesAndRemovesItsEntry() {
        QTemporaryDir directory;
        const QString folder = directory.filePath("new/autostart");
        Autostart autostart(folder, "/opt/my apps/50% \"off\"/clippie");
        QVERIFY(autostart.available() && !autostart.enabled());
        autostart.setEnabled(true);
        QVERIFY(autostart.enabled() && !autostart.failed());
        QFile entry(folder + "/clippie.desktop");
        QVERIFY(entry.open(QIODevice::ReadOnly));
        QVERIFY(entry.readAll().contains(R"(Exec="/opt/my apps/50%% \\"off\\"/clippie")"));
        autostart.setEnabled(false);
        QVERIFY(!autostart.enabled() && !autostart.failed());

        Autostart blocked("/proc/clippie", "/usr/bin/clippie");
        blocked.setEnabled(true);
        QVERIFY(blocked.failed() && !blocked.enabled());
    }

    void autostartIsUnavailableFromABuildFolder() {
        QTemporaryDir directory;
        QFile cache(directory.filePath("CMakeCache.txt"));
        QVERIFY(cache.open(QIODevice::WriteOnly));
        QVERIFY(!Autostart(directory.path(), directory.filePath("clippie")).available());
    }

    void pastesLongTextWithoutSavingItAgain() {
        QTemporaryDir directory;
        ClipboardMonitor clipboard;
        QSignalSpy copied(&clipboard, &ClipboardMonitor::textCopied);
        TextPaster paster(clipboard, fakeHyprctl(directory, R"({"address":"0x1","class":"foot"})"), "/bin/false");
        paster.paste("line one\nline two");
        QTRY_VERIFY(!paster.busy());
        QVERIFY(logOf(directory).contains("CTRL SHIFT"));
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("line one\nline two"));
        QCOMPARE(copied.count(), 0);
        QGuiApplication::clipboard()->setText("copied by the user");
        QTRY_COMPARE(copied.count(), 1);
    }

    void aDragWithoutNewSelectionCopiesNothing() {
        ClipboardMonitor clipboard;
        QSignalSpy copied(&clipboard, &ClipboardMonitor::selectionCopied);
        clipboard.beginSelection();
        clipboard.finishSelection({0, 0, 10, 10});
        QTest::qWait(250);
        QCOMPARE(copied.count(), 0);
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
