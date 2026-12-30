#include <QFile>
#include <QMimeData>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QtTest>
#include <future>
#include <memory>

#include "autostart.h"
#include "clipboard_monitor.h"
#include "single_instance.h"
#include "text_paster.h"
#include "copy_reader.h"
#include "fake_github.h"
#include "pictures.h"
#include "this_computer.h"
#include "updater.h"

// Counts what is read, and never reaches an end.
struct EndlessSource : CopySource {
    QStringList offered;
    QMap<QString, qsizetype> asked;
    QStringList formats() override { return offered; }
    Piece read(const QString &format, qsizetype limit) override {
        asked[format] = limit;
        return {{}, Piece::TooLarge};
    }
};

    static constexpr CopyReader::Wants Everything{.privateText = true, .image = true, .files = true};
#ifdef Q_OS_WIN
    static constexpr auto SomeFile = "file:///C:/Users/me/photo.png";
#else
    static constexpr auto SomeFile = "file:///home/me/photo.png";
#endif

class PlatformTests : public QObject {
    Q_OBJECT

private slots:
    void offersOnlyNewerVersions() {
        QTemporaryDir directory;
        FakeGitHub github("v0.10.0", "clippie" + Updater::fileSuffix(), "new");
        const auto stateFor = [&](const QString &current) {
            Updater updater({.currentVersion = current, .folder = directory.filePath("update"), .latestRelease = github.url("/latest")});
            updater.check();
            QTest::qWait(300);
            return updater.state();
        };
        QCOMPARE(stateFor("0.9.0"), Updater::Available);
        QCOMPARE(stateFor("0.10.0"), Updater::Idle);
        QCOMPARE(stateFor("0.11.0"), Updater::Idle);
    }

    void looksAgainWhenThereIsNoNetworkYet() {
        QTemporaryDir directory;
        auto github = std::make_unique<FakeGitHub>("v2.0.0", "clippie" + Updater::fileSuffix(), "new");
        const QUrl latest = github->url("/latest");
        const quint16 port = github->serverPort();
        github->close();
        Updater updater({.currentVersion = "1.0.0", .folder = directory.filePath("update"), .latestRelease = latest, .retriesMs = {500}});
        updater.check();
        QTest::qWait(200);
        QVERIFY(!updater.asking());
        QVERIFY(github->listen(QHostAddress::LocalHost, port));
        QTRY_COMPARE(updater.state(), Updater::Available);
    }

    void refusesAChangedDownload() {
        QTemporaryDir directory;
        FakeGitHub github("v2.0.0", "clippie" + Updater::fileSuffix(), "new");
        Updater updater({.currentVersion = "1.0.0", .folder = directory.filePath("update"), .latestRelease = github.url("/latest"),
                         .elevate = "true"});
        QSignalSpy installed(&updater, &Updater::installed);
        updater.check();
        QTRY_COMPARE(updater.state(), Updater::Available);
        for (const char *content : {"bad", "much longer than it should be", ""}) {
            github.replaceFile(content);
            updater.accept();
            QCOMPARE(updater.state(), Updater::Downloading);
            QTRY_COMPARE(updater.state(), Updater::Failed);
        }
        QCOMPARE(installed.count(), 0);
        updater.decline();
        QVERIFY(!updater.asking());
    }

    void stopsADownload() {
        QTemporaryDir directory;
        FakeGitHub github("v2.0.0", "clippie" + Updater::fileSuffix(), "new");
        github.stallFile();
        Updater updater({.currentVersion = "1.0.0", .folder = directory.filePath("update"), .latestRelease = github.url("/latest")});
        updater.check();
        QTRY_COMPARE(updater.state(), Updater::Available);
        updater.accept();
        QTest::qWait(100);
        QCOMPARE(updater.state(), Updater::Downloading);
        updater.decline();
        QTest::qWait(100);
        QCOMPARE(updater.state(), Updater::Idle);
    }

    void onlyUpdatesInstalledCopies() {
        QTemporaryDir directory;
        QVERIFY(!Updater::canInstall(directory.filePath("bin/clippie.exe"), "1.0.0"));
        QVERIFY(!Updater::canInstall("/usr/bin/clippie", "0.0.0"));
#ifdef Q_OS_WIN
        QFile uninstaller(directory.filePath("unins000.exe"));
        QVERIFY(QDir(directory.path()).mkdir("bin") && uninstaller.open(QIODevice::WriteOnly));
        QVERIFY(Updater::canInstall(directory.filePath("bin/clippie.exe"), "1.0.0"));
#endif
    }

    // Windows gives a text back with other line breaks than it was placed with.
    void placedTextIsRecognised() {
        QVERIFY(ClipboardMonitor::isSameText("a\r\nb", "a\nb"));
        QVERIFY(ClipboardMonitor::isSameText("a\nb", "a\nb"));
        QVERIFY(!ClipboardMonitor::isSameText("a\nb", "a b"));
    }

    static FoundCopy readFrom(const QMimeData &data, const CopyReader::Wants &wants = {.privateText = false, .image = true}) {
        MimeDataSource source(&data);
        return CopyReader::read(source, wants);
    }

    void keepsOrdinaryText() {
        QMimeData data;
        data.setText(" hello\n");
        QCOMPARE(readFrom(data).text, std::optional<QString>(" hello\n"));
        // Apps such as spreadsheets add a picture of the text.
        data.setData("image/png", Pictures::plain(10, 10));
        QCOMPARE(readFrom(data).text, std::optional<QString>(" hello\n"));
        QVERIFY(!readFrom(data).image);
    }

    void ignoresPasswordsBlankAndOversizedText() {
        QMimeData password;
        password.setText("hunter2");
        password.setData("x-kde-passwordManagerHint", "secret");
        QVERIFY(readFrom(password).isPrivate && !readFrom(password).text);
        QCOMPARE(readFrom(password, {.privateText = true}).text, std::optional<QString>("hunter2"));

        QMimeData privateOnWindows;
        privateOnWindows.setText("hunter2");
        privateOnWindows.setData("application/x-qt-windows-mime;value=\"CanIncludeInClipboardHistory\"", QByteArray(4, '\0'));
        QVERIFY(readFrom(privateOnWindows).isPrivate && !readFrom(privateOnWindows).text);
        // The mark is there, but another program kept it from being read.
        privateOnWindows.setData("application/x-qt-windows-mime;value=\"CanIncludeInClipboardHistory\"", QByteArray());
        QVERIFY(readFrom(privateOnWindows).isPrivate && !readFrom(privateOnWindows).text);

        QMimeData files;
        files.setUrls({QUrl("file:///home/me/photo.png")});
        files.setData("image/png", Pictures::plain(10, 10));
        QVERIFY(!readFrom(files).text && !readFrom(files).image);

        QMimeData blank;
        blank.setText(" \n\t");
        QVERIFY(!readFrom(blank).text);

        QMimeData oversized;
        oversized.setText(QString(ClipboardMonitor::MaxTextLength + 1, 'x'));
        QVERIFY(!readFrom(oversized).text);
        QVERIFY(readFrom({}).isEmpty);
    }

    void filesComeBeforeTheirNamesAndPicture() {
        QMimeData data;
        data.setUrls({QUrl(SomeFile)});
        data.setText("/home/me/photo.png");
        data.setData("image/png", Pictures::plain(10, 10));
        data.setData("x-special/gnome-copied-files", QByteArray("copy\n") + SomeFile);
        data.setData("application/x-kde-cutselection", "0");
        const FoundCopy copy = readFrom(data, Everything);
        QVERIFY(copy.files && !copy.text && !copy.image && !copy.refusedImage);
        QCOMPARE(copy.files->paths, QStringList(QUrl(SomeFile).toLocalFile()));

        QMimeData link;
        link.setUrls({QUrl("https://example.org/")});
        link.setText("https://example.org/");
        QCOMPARE(readFrom(link, Everything).text, std::optional<QString>("https://example.org/"));
        QVERIFY(!readFrom(link, Everything).files);
    }

    // They are about to move, so nothing about them stays true.
    void cutFilesAreIgnored() {
        for (const auto &[format, mark] : {std::pair("x-special/gnome-copied-files", "cut\nfile:///home/me/photo.png"),
                                           std::pair("application/x-kde-cutselection", "1")}) {
            QMimeData data;
            data.setUrls({QUrl(SomeFile)});
            data.setText("/home/me/photo.png");
            data.setData(format, mark);
            const FoundCopy copy = readFrom(data, Everything);
            QVERIFY(!copy.files && !copy.text && !copy.image && !copy.refusedImage);
        }
    }

    void privateFilesAreNotKept() {
        QMimeData data;
        data.setUrls({QUrl(SomeFile)});
        data.setData("x-kde-passwordManagerHint", "secret");
        const FoundCopy copy = readFrom(data, Everything);
        QVERIFY(copy.isPrivate && !copy.files);
    }

    void readsOnlyUsableImages() {
        QMimeData image;
        image.setData("image/png", Pictures::plain(30, 20));
        QCOMPARE(readFrom(image).image->size, QSize(30, 20));
        const FoundCopy unasked = readFrom(image, {});
        QVERIFY(!unasked.image && !unasked.refusedImage);
        image.setData("x-kde-passwordManagerHint", "secret");
        for (const bool wantsPrivate : {false, true})
            QVERIFY(!readFrom(image, {.privateText = wantsPrivate, .image = true}).image);

        QMimeData damaged;
        damaged.setData("image/png", "png");
        QVERIFY(!readFrom(damaged).image && readFrom(damaged).refusedImage);
        QMimeData drawing;
        drawing.setData("image/svg+xml", "<svg/>");
        QVERIFY(!readFrom(drawing).image && !readFrom(drawing).refusedImage);
        QMimeData ours;
        ours.setData("image/png", Pictures::plain(30, 20));
        ours.setData("application/x-clippie", "1");
        QVERIFY(readFrom(ours).isOurs && !readFrom(ours).image);
    }

    void neverReadsWithoutALimit() {
        EndlessSource source;
        source.offered = QStringList{"x-kde-passwordManagerHint", "text/plain", "text/uri-list", "image/png", "text/html"};
        const FoundCopy copy = CopyReader::read(source, {.privateText = true, .image = true, .files = true});
        QVERIFY(!copy.text && !copy.files && !copy.image && copy.refusedImage);
        QCOMPARE(source.asked["text/uri-list"], ClipFiles::MaxListBytes);
        QVERIFY(source.asked["x-kde-passwordManagerHint"] < 1024);
        QCOMPARE(source.asked["text/plain"], 3 * 1024 * 1024);
        QCOMPARE(source.asked["image/png"], ClipImage::MaxBytes);
        QVERIFY(!source.asked.contains("text/html"));
    }

    void noFileNameRunsACommandInATerminal() {
        struct TerminalPaster : TextPaster {
            using TextPaster::TextPaster;
            int placed = 0;
            void deliver(const QString &text) override {
                if (!placeOnClipboard(text, Target::Terminal))
                    return;
                ++placed;
                finish();
            }
        };
        QTemporaryDir folder;
        QFile file(folder.filePath("$(calc).txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        ClipboardMonitor clipboard;
        TerminalPaster paster(clipboard);
        paster.pasteFiles(*ClipFiles::fromPaths({file.fileName()}));
        QTRY_VERIFY(!paster.busy());
#ifdef Q_OS_WIN
        QCOMPARE(paster.placed, 0);
        QVERIFY(!paster.problem().isEmpty());
#else
        QCOMPARE(paster.placed, 1);
        QCOMPARE(QGuiApplication::clipboard()->text(), "'" + file.fileName() + "'");
#endif
        paster.paste("next"); // It does not get stuck.
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("next"));
        QVERIFY(paster.problem().isEmpty());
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
