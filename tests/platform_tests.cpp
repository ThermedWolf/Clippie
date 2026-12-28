#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QtTest>
#include <future>

#include "autostart.h"
#include "clipboard_monitor.h"
#include "single_instance.h"
#include "text_paster.h"
#include "this_computer.h"

class PlatformTests : public QObject {
    Q_OBJECT

private slots:
    // Windows gives a text back with other line breaks than it was placed with.
    void placedTextIsRecognised() {
        QVERIFY(ClipboardMonitor::isSameText("a\r\nb", "a\nb"));
        QVERIFY(ClipboardMonitor::isSameText("a\nb", "a\nb"));
        QVERIFY(!ClipboardMonitor::isSameText("a\nb", "a b"));
    }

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

        QMimeData privateOnWindows;
        privateOnWindows.setText("hunter2");
        privateOnWindows.setData("application/x-qt-windows-mime;value=\"CanIncludeInClipboardHistory\"", QByteArray(4, '\0'));
        QVERIFY(!ClipboardMonitor::textToKeep(&privateOnWindows));
        // The mark is there, but another program kept it from being read.
        privateOnWindows.setData("application/x-qt-windows-mime;value=\"CanIncludeInClipboardHistory\"", QByteArray());
        QVERIFY(!ClipboardMonitor::textToKeep(&privateOnWindows));

        QMimeData files;
        files.setUrls({QUrl("file:///home/me/photo.png")});
        QVERIFY(!ClipboardMonitor::textToKeep(&files));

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

    void typingNeverTakesLong() {
        QCOMPARE(TextPaster::typingDelay(1), 12);
        for (int length = 1; length <= TextPaster::MaxTypedLength; ++length)
            QVERIFY(TextPaster::typingDelay(length) >= 1 && TextPaster::typingDelay(length) * length <= 700);
    }

    void laptopsAreToldFromDesktops() {
        for (const char *type : {"9\n", "10\n", "31\n"})
            QCOMPARE(ThisComputer::kindFromChassis(type), DeviceKind::Laptop);
        for (const char *type : {"3\n", "35\n", "", "unknown"})
            QCOMPARE(ThisComputer::kindFromChassis(type), DeviceKind::Desktop);
        QVERIFY(ThisComputer::kind() != DeviceKind::Unknown);
    }

    void autostartIsUnavailableFromABuildFolder() {
        QTemporaryDir directory;
        QFile cache(directory.filePath("CMakeCache.txt"));
        QVERIFY(cache.open(QIODevice::WriteOnly));
        QVERIFY(!Autostart(directory.path(), directory.filePath("clippie")).available());
    }

    void secondLaunchHandsOverItsCommand() {
        QTemporaryDir directory;
#ifdef Q_OS_WIN
        const QString socket = QStringLiteral("clippie-test-") + QFileInfo(directory.path()).fileName();
#else
        const QString socket = directory.filePath("clippie.sock");
#endif
        QVERIFY(!SingleInstance::sendToRunning(socket, "history"));
        SingleInstance instance(socket, directory.filePath("clippie.lock"));
        QVERIFY(instance.becomeFirst("history"));
        QSignalSpy received(&instance, &SingleInstance::commandReceived);
        // The second launch is another process, and on Windows it waits for the first to read.
        auto sent = std::async(std::launch::async, [&] { return SingleInstance::sendToRunning(socket, "history"); });
        QTRY_COMPARE(received.count(), 1);
        QVERIFY(sent.get());
        QCOMPARE(received.at(0).at(0).toByteArray(), QByteArray("history"));

        // A Clippie that is busy for a while still counts as running.
        sent = std::async(std::launch::async, [&] { return SingleInstance::sendToRunning(socket, "settings"); });
        QTest::qSleep(2500);
        QTRY_COMPARE(received.count(), 2);
        QVERIFY(sent.get());
    }

#ifdef Q_OS_WIN
    void aLeftoverLockDoesNotStopALaunch() {
        QTemporaryDir directory;
        const QString lockPath = directory.filePath("clippie.lock");
        const QString socket = QStringLiteral("clippie-test-") + QFileInfo(directory.path()).fileName();
        // Cut short by a power failure, and one that names this very process.
        QByteArray own;
        {
            QLockFile lock(lockPath);
            QVERIFY(lock.tryLock());
            QFile file(lockPath);
            QVERIFY(file.open(QIODevice::ReadOnly));
            own = file.readAll();
        }
        QVERIFY(own.startsWith(QByteArray::number(QCoreApplication::applicationPid())));
        for (const QByteArray &leftover : {QByteArray(), QByteArray(40, '\0'), own}) {
            QFile file(lockPath);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(leftover);
            file.close();
            QVERIFY(SingleInstance(socket, lockPath).becomeFirst("history"));
        }
    }
#endif

    void aLaunchWaitsForOneThatIsStillStarting() {
        QTemporaryDir directory;
        const QString lockPath = directory.filePath("clippie.lock");
#ifdef Q_OS_WIN
        const QString socket = QStringLiteral("clippie-test-") + QFileInfo(directory.path()).fileName();
#else
        const QString socket = directory.filePath("clippie.sock");
#endif
        QLockFile starting(lockPath);
        QVERIFY(starting.tryLock());
        auto second = std::async(std::launch::async, [&] { return SingleInstance(socket, lockPath).becomeFirst("settings"); });
        QTest::qWait(400);
        QLocalServer server;
        QVERIFY(server.listen(socket));
        QByteArray received;
        connect(&server, &QLocalServer::newConnection, &server, [&] {
            QLocalSocket *client = server.nextPendingConnection();
            const auto read = [&received, client] { received += client->readAll(); };
            connect(client, &QLocalSocket::readyRead, &server, read);
            read();
        });
        QTRY_COMPARE(received, QByteArray("settings\n"));
        QVERIFY(!second.get());

        // Once that one is gone, the next launch is the first again.
        server.close();
        starting.unlock();
        QVERIFY(SingleInstance(socket, lockPath).becomeFirst("history"));
    }
};

QTEST_MAIN(PlatformTests)
#include "platform_tests.moc"
