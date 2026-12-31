#include <QDir>
#include <QAbstractItemModelTester>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>
#include <future>
#include <memory>

#include "bar_controller.h"
#include "history_model.h"
#include "chord_tracker.h"
#include "history_store.h"
#include "image_previews.h"
#include "local_files.h"
#include "letter_places.h"
#include "pictures.h"
#include "received_files.h"
#include "release.h"
#include "settings.h"
#include "shortcut_keys.h"
#include "translator.h"

class CoreTests : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_directory;
    int m_files = 0;

    QString newPath() { return m_directory.filePath(QStringLiteral("sub/%1.db").arg(++m_files)); }

    static QStringList previews(const HistoryStore &store) {
        QStringList texts;
        for (const ClipSummary &clip : store.recent())
            texts << clip.preview;
        return texts;
    }

private slots:
    void storeKeepsNewestFirst() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        for (const char *text : {"one", "two", "three"})
            QVERIFY(store.add(text));
        QCOMPARE(previews(store), QStringList({"three", "two", "one"}));
    }

    void copyingAgainMovesToFront() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        for (const char *text : {"one", "two", "one"})
            QVERIFY(store.add(text));
        QCOMPARE(previews(store), QStringList({"one", "two"}));
    }

    void storeDropsTheOldestBeyondTheLimit() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        for (int i = 0; i <= HistoryStore::MaxClips; ++i)
            QVERIFY(store.add(QString::number(i)));
        const QStringList texts = previews(store);
        QCOMPARE(texts.size(), HistoryStore::MaxClips);
        QCOMPARE(texts.constLast(), QStringLiteral("1"));
    }

    void copiesOfFriendsNeverPushOutOwnOnes() {
        HistoryStore store;
        const QString path = newPath();
        QVERIFY(store.open(path, keyOf('a')));
        constexpr int MostOfFriends = HistoryStore::MaxClips / HistoryStore::FriendShare;
        QVERIFY(store.add("mine"));
        QVERIFY(store.add("mine", {}, CopyOrigin::Friend)); // The friend happens to send the same.
        QVERIFY(store.add("mine too", {}, CopyOrigin::Friend));
        QVERIFY(store.add("mine too"));
        QVERIFY(store.add("picked", {}, CopyOrigin::Friend));
        QVERIFY(store.moveToFront(store.recent().constFirst().id));
        QVERIFY(store.addFiles(*ClipFiles::fromPaths({QDir::tempPath() + "/a"}), {}, CopyOrigin::Friend));
        for (int i = 0; i < MostOfFriends; ++i)
            QVERIFY(store.add(QString::number(i), {}, CopyOrigin::Friend));
        const QStringList texts = previews(store);
        QCOMPARE(texts.size(), MostOfFriends + 3);
        QCOMPARE(texts.last(3), QStringList({"picked", "mine too", "mine"}));
        for (int i = 0; i < HistoryStore::MaxClips; ++i)
            QVERIFY(store.add("own " + QString::number(i)));
        QCOMPARE(previews(store).size(), HistoryStore::MaxClips + MostOfFriends);
    }

    void imagesOfFriendsHaveALimitOfTheirOwn() {
        HistoryStore store(2 * 1024 * 1024); // So 512 KB for friends.
        QVERIFY(store.open(newPath(), keyOf('a')));
        const auto image = [](quint32 seed) { return *ClipImage::check(Pictures::noise(300, 300, seed)); }; // About 360 KB.
        QVERIFY(store.addImage(image(1)));
        const QString own = store.recent().constFirst().id;
        for (quint32 seed = 2; seed < 8; ++seed)
            QVERIFY(store.addImage(image(seed), {}, CopyOrigin::Friend));
        QCOMPARE(store.recent().size(), 2);
        QVERIFY(!store.image(own).isEmpty());
        QVERIFY(store.addImage(image(1), {}, CopyOrigin::Friend)); // Already there, so it stays the user's.
        QVERIFY(store.addImage(image(9), {}, CopyOrigin::Friend));
        QVERIFY(!store.image(own).isEmpty());
    }

    void storeReturnsFullTextUnchanged() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        const QString text = "  '; DROP TABLE clips; -- 😀\n" + QString(2000, 'x') + "\n";
        QVERIFY(store.add(text));
        const auto clips = store.recent();
        QCOMPARE(clips.size(), 1);
        QVERIFY(clips.constFirst().preview.size() <= HistoryStore::PreviewLength);
        QCOMPARE(store.text(clips.constFirst().id), text);
    }

    void historySurvivesReopening() {
        const QString path = newPath();
        {
            HistoryStore store;
            QVERIFY(store.open(path));
            QVERIFY(store.add("kept"));
        }
        HistoryStore reopened;
        QVERIFY(reopened.open(path));
        QCOMPARE(previews(reopened), QStringList("kept"));
    }

    static HistoryStore::KeySource keyOf(char filling) {
        return [filling](bool) { return std::optional(QByteArray(HistoryCipher::KeyLength, filling)); };
    }

    static QByteArray contentOf(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    void encryptedHistoryHidesTheText() {
        const QString path = newPath();
        {
            HistoryStore store;
            QVERIFY(store.open(path, keyOf('a')));
            QVERIFY(store.isEncrypted());
            QVERIFY(store.add("secret words"));
            QVERIFY(store.add("secret words"));
            QCOMPARE(previews(store), QStringList("secret words"));
        }
        QVERIFY(!contentOf(path).contains("secret words"));
        HistoryStore reopened;
        QVERIFY(reopened.open(path, keyOf('a')));
        QCOMPARE(reopened.text(reopened.recent().constFirst().id), QStringLiteral("secret words"));
    }

    void readableHistoryGetsEncrypted() {
        const QString path = newPath();
        {
            HistoryStore store;
            QVERIFY(store.open(path));
            QVERIFY(store.add("written before"));
        }
        QVERIFY(contentOf(path).contains("written before"));
        {
            HistoryStore store;
            QVERIFY(store.open(path, keyOf('a')));
            QCOMPARE(previews(store), QStringList("written before"));
            QVERIFY(store.add("written before"));
            QCOMPARE(previews(store), QStringList("written before"));
        }
        QVERIFY(!contentOf(path).contains("written before"));
    }

    void encryptedHistoryStaysClosedWithoutItsKey() {
        const QString path = newPath();
        {
            HistoryStore store;
            QVERIFY(store.open(path, keyOf('a')));
            QVERIFY(store.add("kept"));
        }
        for (const HistoryStore::KeySource &keys : {HistoryStore::KeySource(), keyOf('b')}) {
            HistoryStore store;
            QVERIFY(!store.open(path, keys));
            QVERIFY(!store.add("lost"));
        }
        HistoryStore store;
        QVERIFY(store.open(path, keyOf('a')));
        QCOMPARE(previews(store), QStringList("kept"));
    }

    void historyStaysReadableWithoutAKeyring() {
        HistoryStore store;
        QVERIFY(store.open(newPath(), [](bool) { return std::optional<QByteArray>(); }));
        QVERIFY(!store.isEncrypted());
        QVERIFY(store.add("kept"));
        QCOMPARE(previews(store), QStringList("kept"));
    }

    // A keyring can seem to save the key while it did not, for example after a refused question.
    void historyStaysReadableWhenTheKeyWasNotReallySaved() {
        const QString path = newPath();
        const HistoryStore::KeySource forgets = [](bool mayCreate) {
            return mayCreate ? std::optional(QByteArray(HistoryCipher::KeyLength, 'a')) : std::nullopt;
        };
        for (const char *text : {"first", "second"}) {
            HistoryStore store;
            QVERIFY(store.open(path, forgets));
            QVERIFY(!store.isEncrypted());
            QVERIFY(store.add(text));
        }
        HistoryStore store;
        QVERIFY(store.open(path, keyOf('b'))); // The keyring works again.
        QVERIFY(store.isEncrypted());
        QCOMPARE(previews(store), QStringList({"second", "first"}));
    }

    void changedCopyDoesNotDecrypt() {
        const HistoryCipher cipher(QByteArray(HistoryCipher::KeyLength, 'a'));
        QByteArray sealed = cipher.encrypt("text");
        QCOMPARE(cipher.decrypt(sealed), std::optional(QByteArray("text")));
        sealed[sealed.size() - 1] = char(sealed.back() ^ 1);
        QVERIFY(!cipher.decrypt(sealed));
    }

    void onlyUsableImagesAreAccepted() {
        const auto image = ClipImage::check(Pictures::plain(1000, 100));
        QVERIFY(image);
        QCOMPARE(image->size, QSize(1000, 100));
        QCOMPARE(QImage::fromData(image->preview).size(), QSize(480, 48));
        // A small one is not blown up, and a thin one does not disappear.
        QCOMPARE(QImage::fromData(ClipImage::check(Pictures::plain(10, 20))->preview).size(), QSize(10, 20));
        QCOMPARE(QImage::fromData(ClipImage::check(Pictures::plain(5000, 1))->preview).size(), QSize(480, 1));

        QImage picture(10, 10, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QVERIFY(!ClipImage::check(Pictures::fileOf(picture, "jpg")));
        QVERIFY(!ClipImage::check(Pictures::fileOf(picture, "bmp")));
        QVERIFY(!ClipImage::check("<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10'/>"));
        QVERIFY(!ClipImage::check({}));
        const QByteArray large = Pictures::noise(200, 200, 1);
        QVERIFY(!ClipImage::check(large.first(large.size() / 2)));
        QVERIFY(!ClipImage::check(Pictures::plain(10, 10) + QByteArray(ClipImage::MaxBytes, 'x')));
    }

    static QByteArray dibOf(const QImage &image) { return Pictures::fileOf(image, "bmp").sliced(14); }

    void pixelsFromWindowsAreCheckedToo() {
        const QImage noise = QImage::fromData(Pictures::noise(31, 20, 1));
        for (const auto format : {QImage::Format_RGB32, QImage::Format_Indexed8, QImage::Format_Mono}) {
            const QImage picture = noise.convertToFormat(format);
            const auto image = ClipImage::checkDib(dibOf(picture));
            QVERIFY(image);
            QCOMPARE(QImage::fromData(image->png).convertToFormat(QImage::Format_ARGB32), picture.convertToFormat(QImage::Format_ARGB32));
        }
        const QByteArray dib = dibOf(noise);
        const auto changed = [&dib](qsizetype at, quint32 value) {
            QByteArray copy = dib;
            qToLittleEndian(value, copy.data() + at);
            return copy;
        };
        QVERIFY(ClipImage::checkDib(changed(8, quint32(-20)))); // From top to bottom.
        QVERIFY(!ClipImage::checkDib({}));
        QVERIFY(!ClipImage::checkDib(dib.first(20)));
        QVERIFY(!ClipImage::checkDib(dib.first(dib.size() - 1)));
        QVERIFY(!ClipImage::checkDib(Pictures::plain(31, 20)));
        QVERIFY(!ClipImage::checkDib(changed(0, 0xffffffff))); // The length of the header.
        QVERIFY(!ClipImage::checkDib(changed(4, 0x7fffffff)));
        QVERIFY(!ClipImage::checkDib(changed(4, quint32(-31))));
        QVERIFY(!ClipImage::checkDib(changed(8, 0x80000000)));
        QVERIFY(!ClipImage::checkDib(changed(16, 5))); // Holds a PNG instead of pixels.
        QVERIFY(!ClipImage::checkDib(changed(32, 0xffffffff))); // The number of colors.
        // All its pixels are there, but there are too many.
        QVERIFY(!ClipImage::checkDib(dibOf(QImage(10000, 5001, QImage::Format_Mono))));
    }

    // A few bytes that say they are an image of many gigabytes.
    void imagesThatUnpackToGigabytesAreRefused() {
        for (const QSize size : {QSize(60000, 60000), QSize(50'000'001, 1), QSize(0x7fffffff, 0x7fffffff)}) {
            QByteArray png = Pictures::plain(1, 1);
            // The size is at the start, followed by a checksum.
            for (int i = 0; i < 4; ++i) {
                png[16 + i] = char(size.width() >> (24 - 8 * i));
                png[20 + i] = char(size.height() >> (24 - 8 * i));
            }
            const quint32 checksum = crcOf(png.sliced(12, 17));
            for (int i = 0; i < 4; ++i)
                png[29 + i] = char(checksum >> (24 - 8 * i));
            QElapsedTimer time;
            time.start();
            QVERIFY(!ClipImage::check(png));
            QVERIFY(time.elapsed() < 500);
        }
    }

    static QByteArray partOf(const QByteArray &nameAndData) {
        const auto number = [](quint32 value) {
            QByteArray bytes(4, Qt::Uninitialized);
            qToBigEndian(value, bytes.data());
            return bytes;
        };
        return number(quint32(nameAndData.size() - 4)) + nameAndData + number(crcOf(nameAndData));
    }

    // They are compressed, so many of them in a small file would fill the memory.
    void notesInAnImageAreNeverUnpacked() {
        const QByteArray png = Pictures::plain(10, 10);
        const QByteArray compressed = qCompress(QByteArray(1'000'000, 'x')).sliced(4); // Qt puts the length in front.
        const qsizetype start = 33; // After the signature and the size.
        QByteArray notes;
        for (int i = 0; i < 50; ++i)
            notes += partOf(QByteArray("zTXtnote\0\0", 10) + compressed);
        notes += partOf(QByteArray("tEXtplace\0home", 14)) + partOf(QByteArray("iTXtplace\0\0\0\0\0home", 18));
        const auto image = ClipImage::check(QByteArray(png).insert(start, notes));
        QVERIFY(image);
        QCOMPARE(image->png, png);
        QVERIFY(QImage::fromData(image->preview).textKeys().isEmpty());

        // A part that says it is longer than the file, and something behind the end.
        QVERIFY(!ClipImage::check(QByteArray(png).insert(start, QByteArray("\xff\xff\xff\xffzTXt", 8))));
        QCOMPARE(ClipImage::check(png + "more")->png, png);
    }

    static ClipFiles filesAt(const QStringList &paths, qint64 size = ClipFiles::UnknownSize) {
        ClipFiles files = *ClipFiles::fromPaths(paths);
        files.size = size;
        return files;
    }
#ifdef Q_OS_WIN
    static QString inHome(const QString &name) { return "C:/Users/me/" + name; }
#else
    static QString inHome(const QString &name) { return "/home/me/" + name; }
#endif

    void onlyLocalPathsAreAccepted() {
        for (const char *good : {"/home/me/a b.txt", "/", "/home/me/caf\u00e9 (1)'s.txt", "/home/me/a:b?.txt"})
            QVERIFY2(ClipFiles::isUnixPath(good), good);
        for (const char *bad : {"", "relative", "//server/file", "/home/me/a\nrm -rf x", "/home/me/a\x1b[2J", "/home/me/a\u2028b", "/home/me/\ufffd"})
            QVERIFY2(!ClipFiles::isUnixPath(bad), bad);

        for (const char *good : {"C:/Users/me/a b.txt", "d:/", "//server/share/file.txt"})
            QVERIFY2(ClipFiles::isWindowsPath(good), good);
        for (const char *bad : {"", "/", "/x", "C:", "C:file", "1:/x", "//", "//server", "//server/", "//./PhysicalDrive0", "//?/C:/x",
                                "///share/x", "C:/file:hidden", "//server@80/a:b", "C:/a|b", "C:/a\"b", "C:/*", "C:/a\nb", "C:\\x"})
            QVERIFY2(!ClipFiles::isWindowsPath(bad), bad);
    }

    void readsListsOfFiles() {
#ifdef Q_OS_WIN
        const QByteArray home = "file:///C:/Users/me/";
#else
        const QByteArray home = "file:///home/me/";
#endif
        const auto files = ClipFiles::fromUriList("# a remark\r\n" + home + "a%20b%25.txt\r\n" + home + "caf%C3%A9/\r\n" + '\0');
        QVERIFY(files);
        QCOMPARE(files->paths, QStringList({inHome("a b%.txt"), inHome(QStringLiteral("caf\u00e9/"))}));
        QCOMPARE(files->names(), QStringLiteral("a b%.txt\ncaf\u00e9"));
        QCOMPARE(ClipFiles::fromUriList(files->toUriList())->paths, files->paths);
        QCOMPARE(ClipFiles::fromUriList(QByteArray(home).replace("file://", "file://localhost") + "a")->paths, QStringList(inHome("a")));

        for (const QByteArray &bad : {QByteArray(), QByteArray("https://example.org/a.txt"), home + "a\nsftp://host/b", home + "a%0Ab",
                                      home + "a?query", home + "a#part", QByteArray("a.txt"), QByteArray("file:a.txt")})
            QVERIFY2(!ClipFiles::fromUriList(bad), bad.constData());
#ifndef Q_OS_WIN
        QVERIFY(!ClipFiles::fromUriList("file://server/share/a"));
        QVERIFY(!ClipFiles::fromUriList("file:////server/share/a"));
        QVERIFY(!ClipFiles::fromUriList(home + "%ff"));
#endif
    }

    void namesOfFilesCannotDeceive() {
        QCOMPARE(filesAt({inHome(QStringLiteral("photo\u202egnp.exe"))}).names(), QStringLiteral("photo\ufffdgnp.exe"));
        QCOMPARE(ClipFiles::quotedForUnix("/home/me/a-b_1.txt"), QStringLiteral("/home/me/a-b_1.txt"));
        QCOMPARE(ClipFiles::quotedForUnix("/tmp/a b"), QStringLiteral("'/tmp/a b'"));
        QCOMPARE(ClipFiles::quotedForUnix("/tmp/$(id)"), QStringLiteral("'/tmp/$(id)'"));
        QCOMPARE(ClipFiles::quotedForUnix("/tmp/it's; id"), QStringLiteral("'/tmp/it'\\''s; id'"));
        QCOMPARE(ClipFiles::quotedForUnix("/tmp/a\\b"), QStringLiteral("'/tmp/a'\\\\'b'"));
        QCOMPARE(ClipFiles::quotedForUnix("/tmp/\\'; id"), QStringLiteral("'/tmp/'\\\\''\\''; id'"));

        const auto onWindows = [](const QString &path) { return ClipFiles::quotedForWindows(path).value_or("refused"); };
        QCOMPARE(onWindows("C:/a/b.txt"), QStringLiteral("C:\\a\\b.txt"));
        QCOMPARE(onWindows("C:/"), QStringLiteral("C:\\"));
        QCOMPARE(onWindows("C:/a & b"), QStringLiteral("\"C:\\a & b\""));
        QCOMPARE(onWindows("C:/a,b/"), QStringLiteral("\"C:\\a,b\""));
        QCOMPARE(onWindows("C:/100% it's (1).txt"), QStringLiteral("\"C:\\100% it's (1).txt\""));
        for (const char *acts : {"C:/$(calc).txt", "C:/$home", "C:/a`b", "C:/%PATH%", "C:/a\u201c;calc", "C:/a\u201d;calc", "C:/a\u201e;calc"})
            QCOMPARE(onWindows(acts), QStringLiteral("refused"));
    }

    void asksTheSystemAboutFiles() {
        QTemporaryDir folder;
        const QString first = folder.filePath("first"), second = folder.filePath("second"), gone = folder.filePath("gone");
        for (const QString &path : {first, second}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly) && file.write("12345") == 5);
        }
        QCOMPARE(LocalFiles::look({first, second}).size, 10);
        QVERIFY(LocalFiles::look({first, second}).gone.isEmpty());
        QCOMPARE(LocalFiles::look({first, folder.path()}).size, ClipFiles::UnknownSize);
        QCOMPARE(LocalFiles::look({first, gone, first + "/below"}).gone, QStringList({gone, first + "/below"}));

        LocalFiles::Look later;
        LocalFiles::lookLater({gone}, this, [&later](const LocalFiles::Look &look) { later = look; });
        QTRY_COMPARE(later.gone, QStringList(gone));
    }

    void namesFromOtherDevicesAreMadeSafe() {
        const std::initializer_list<std::pair<QString, QString>> names{
            {"report.pdf", "report.pdf"}, {".bashrc", ".bashrc"},     {"../../x", ".._.._x"},  {"..", "file"},
            {"", "file"},                 {" . ", "file"},            {"a\nb\0c", "a_b"},      {"a:b|c?", "a_b_c_"},
            {"CON", "_CON"},              {"nul.tar.gz", "_nul.tar.gz"}, {"com\u00B9", "_com\u00B9"}, {"console", "console"},
            {"end. ", "end"},             {QStringLiteral("photo\u202Egnp.exe"), "photo_gnp.exe"}};
        for (const auto &[name, safe] : names)
            QCOMPARE(ReceivedFiles::safeName(name), safe);
        QVERIFY(!ReceivedFiles::safeName(QString(QChar(0xD83D)) + "a").at(0).isSurrogate()); // Half an emoji.
        const QString large = ReceivedFiles::safeName(QStringLiteral("\U0001F600").repeated(500) + ".jpeg");
        QVERIFY(large.endsWith(".jpeg") && large.size() <= ReceivedFiles::LongestName && large.toUtf8().size() <= 240);
        QCOMPARE(QString::fromUtf8(large.toUtf8()), large);
    }

    void receivedFilesDoNotStay() {
        QTemporaryDir parent;
        const QString folder = parent.filePath("data/received");
        const auto receive = [](ReceivedFiles &store, const QByteArray &data) {
            const auto arriving = store.begin({{"a.txt", data.size()}});
            return arriving && arriving->write(data) ? store.finish(*arriving) : std::nullopt;
        };
        QString first;
        {
            ReceivedFiles store(folder);
            const auto files = receive(store, "one");
            QVERIFY(files && files->size == 3);
            first = files->paths.constFirst();
            QVERIFY(!store.begin({{"a.txt", 3}})->write("more"));
            const auto tooShort = store.begin({{"a.txt", 3}});
            QVERIFY(tooShort->write("ab") && !store.finish(*tooShort));
        }
        QVERIFY(QDir(folder).mkdir("arriving-old"));
        QVERIFY(QDir(folder).mkdir("1-from long ago"));
        QVERIFY(QDir(folder).mkdir("something else"));
        ReceivedFiles again(folder);
        QVERIFY(QFile::exists(first));
        QCOMPARE(QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 2); // That one is not Clippie's.
        again.removeUntil(QDateTime::currentDateTime());
        QVERIFY(!QFile::exists(first));

        ReceivedFiles brief(folder, {.keptMs = 200, .totalBytes = 10});
        const QString old = receive(brief, "123456")->paths.constFirst();
        QTest::qWait(5);
        const QString newer = receive(brief, "123456")->paths.constFirst(); // Both do not fit.
        QVERIFY(!QFile::exists(old) && QFile::exists(newer));
        QTRY_VERIFY(!QFile::exists(newer)); // And without anything else happening, it goes.

        // Friends have a quarter on top of that, and only push out each other.
        ReceivedFiles shared(folder, {.totalBytes = 12});
        const auto fromFriend = [&shared] {
            const auto arriving = shared.begin({{"a.txt", 2}}, true);
            return arriving && arriving->write("ab") ? shared.finish(*arriving) : std::nullopt;
        };
        const QString own = receive(shared, "123456789012")->paths.constFirst();
        const QString before = fromFriend()->paths.constFirst();
        QTest::qWait(5);
        const QString after = fromFriend()->paths.constFirst();
        QVERIFY(QFile::exists(own) && !QFile::exists(before) && QFile::exists(after));
        const QString next = receive(shared, "1")->paths.constFirst();
        QVERIFY(!QFile::exists(own) && QFile::exists(after) && QFile::exists(next));
        shared.removeUntil(QDateTime::currentDateTime());
        QVERIFY(!QFile::exists(after) && !QFile::exists(next));

        ReceivedFiles full(folder, {.spareBytes = std::numeric_limits<qint64>::max() / 2});
        QVERIFY(!full.begin({{"a.txt", 3}}));
        QCOMPARE(QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);
    }

    void clearingTellsUntilWhen() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        HistoryModel history(store, 50);
        QSignalSpy cleared(&history, &HistoryModel::cleared);
        history.add("a");
        history.clear();
        history.undoClear();
        history.finishClearNow(); // There is none any more.
        QCOMPARE(history.count(), 1);
        history.clear();
        QTRY_COMPARE(cleared.count(), 1);
        history.add("b");
        history.clear();
        history.finishClearNow();
        QCOMPARE(cleared.count(), 2);
        QVERIFY(!history.canUndoClear() && history.count() == 0);
    }

    // As a network folder whose server is off.
    void aDiskThatDoesNotAnswerHoldsNothingUp() {
        const auto release = std::make_shared<std::promise<void>>();
        const auto hanging = [wait = release->get_future().share()](const QStringList &paths) {
            wait.wait();
            return LocalFiles::Look{.gone = paths};
        };
        QElapsedTimer sinceStart;
        sinceStart.start();
        for (int i = 0; i < 10; ++i)
            QVERIFY(LocalFiles::look({"/x"}, hanging).gone.isEmpty());
        // After a few it does not even ask any more.
        QVERIFY(sinceStart.elapsed() < 6 * LocalFiles::LookLimitMs);
        release->set_value();
        QTRY_COMPARE(LocalFiles::look({"/x"}, [](const QStringList &) { return LocalFiles::Look{.size = 7}; }).size, 7);
    }

    void filesAreSavedByTheirPlace_data() {
        QTest::addColumn<bool>("encrypted");
        QTest::newRow("encrypted") << true;
        QTest::newRow("readable") << false;
    }

    void filesAreSavedByTheirPlace() {
        QFETCH(bool, encrypted);
        const auto keys = encrypted ? keyOf('a') : HistoryStore::KeySource();
        const QString path = newPath();
        const ClipFiles report = filesAt({inHome("tax report.pdf")}, 2048), two = filesAt({inHome("a.txt"), inHome("b.txt")});
        {
            HistoryStore store;
            QVERIFY(store.open(path, keys));
            QVERIFY(store.addFiles(report));
            QVERIFY(store.add("text"));
            QVERIFY(store.addFiles(two));
            QVERIFY(store.addFiles(filesAt(report.paths, 4096))); // Again: it moves to the front.
        }
        QCOMPARE(contentOf(path).contains("report"), !encrypted);
        HistoryStore store;
        QVERIFY(store.open(path, keys));
        QCOMPARE(previews(store), QStringList({"tax report.pdf", "a.txt\nb.txt", "text"}));
        const auto clips = store.recent();
        QCOMPARE(clips.at(0).fileSize, 4096);
        QCOMPARE(clips.at(1).fileCount, 2);
        QCOMPARE(clips.at(1).fileSize, ClipFiles::UnknownSize);
        QVERIFY(!clips.at(2).isFiles() && !store.files(clips.at(2).id));
        QCOMPARE(store.files(clips.at(1).id)->paths, two.paths);

        HistoryModel model(store);
        QCOMPARE(model.data(model.index(1, 0), HistoryModel::FileCountRole).toInt(), 2);
        QCOMPARE(model.textAt(0), QString()); // So they are never typed or shared as a text.
        model.moveToFront(1);
        QCOMPARE(model.filesAt(0)->paths, two.paths);
        QVERIFY(!model.filesAt(2) && !model.filesAt(9));
    }

    void manyFilesTakeOneCard() {
        QStringList paths;
        for (int i = 0; i < 5000; ++i)
            paths << inHome(QStringLiteral("photo %1.jpg").arg(i));
        HistoryStore store;
        QVERIFY(store.open(newPath(), keyOf('a')));
        QVERIFY(store.addFiles(filesAt(paths, 1)));
        const ClipSummary clip = store.recent().constFirst();
        QCOMPARE(clip.fileCount, 5000);
        QVERIFY(clip.preview.startsWith("photo 0.jpg\nphoto 1.jpg\n") && clip.preview.size() <= HistoryStore::PreviewLength);
        QCOMPARE(store.files(clip.id)->paths, paths);
    }

    void filesStayFilesWhenTheHistoryIsEncrypted() {
        const QString path = newPath();
        const ClipFiles file = filesAt({inHome("report.pdf")}, 10);
        {
            HistoryStore store;
            QVERIFY(store.open(path));
            QVERIFY(store.addFiles(file));
        }
        HistoryStore store;
        QVERIFY(store.open(path, keyOf('a')));
        QVERIFY(!contentOf(path).contains("report"));
        QVERIFY(store.addFiles(file)); // Still recognised as the same.
        QCOMPARE(store.recent().size(), 1);
        QCOMPARE(store.files(store.recent().constFirst().id)->paths, file.paths);
    }

    // Another program of the user can write anything into a readable history.
    void aChangedPlaceIsCheckedAgain() {
        const QString path = newPath();
        {
            HistoryStore store;
            QVERIFY(store.open(path));
            QVERIFY(store.addFiles(filesAt({inHome("a")}, 1)));
            QVERIFY(store.add("text"));
        }
        changeFile(path, {"UPDATE clips SET text = '1' || char(10) || 'https://example.org/' WHERE id IN (SELECT id FROM files)"});
        HistoryStore store;
        QVERIFY(store.open(path));
        QCOMPARE(previews(store), QStringList("text"));
        QVERIFY(store.removeUntil(QDateTime::currentDateTime().addDays(1)));
    }

    static quint32 crcOf(const QByteArray &data) {
        quint32 crc = 0xffffffff;
        for (const char byte : data) {
            crc ^= uchar(byte);
            for (int bit = 0; bit < 8; ++bit)
                crc = crc & 1 ? (crc >> 1) ^ 0xedb88320 : crc >> 1;
        }
        return ~crc;
    }

    void imagesAreSavedEncrypted() {
        const QString path = newPath();
        const ClipImage red = *ClipImage::check(Pictures::plain(300, 200));
        {
            HistoryStore store;
            QVERIFY(store.open(path, keyOf('a')));
            QVERIFY(store.addImage(red));
            QVERIFY(store.add("text"));
            QVERIFY(store.addImage(red)); // Again: it moves to the front.
        }
        QVERIFY(!contentOf(path).contains("IHDR"));
        HistoryStore store;
        QVERIFY(store.open(path, keyOf('a')));
        const auto clips = store.recent();
        QCOMPARE(clips.size(), 2);
        QCOMPARE(clips.at(0).imageSize, QSize(300, 200));
        QCOMPARE(store.image(clips.at(0).id), red.png);
        QCOMPARE(store.imagePreview(clips.at(0).id), red.preview);
        QCOMPARE(store.text(clips.at(0).id), QString());
        QVERIFY(!clips.at(1).isImage());
        QCOMPARE(store.image(clips.at(1).id), QByteArray());

        ImagePreviews previews(store);
        QCOMPARE(previews.requestImage(clips.at(0).id, nullptr, {}).size(), QSize(300, 200));
        QVERIFY(previews.requestImage("no such copy", nullptr, {}).isNull());

        HistoryModel model(store);
        QCOMPARE(model.data(model.index(0, 0), HistoryModel::ImageRole).toString(), "image://copies/" + clips.at(0).id);
        QCOMPARE(model.data(model.index(1, 0), HistoryModel::ImageRole).toString(), QString());
        model.moveToFront(1);
        QCOMPARE(model.textAt(0), QStringLiteral("text"));
        QCOMPARE(model.imageAt(1), red.png);
        QCOMPARE(model.imageAt(0), QByteArray());
    }

    void withoutAKeyImagesAreNotSaved() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        QVERIFY(!store.keepsImages());
        const ClipImage image = *ClipImage::check(Pictures::plain(10, 10));
        QVERIFY(!store.addImage(image));
        HistoryModel model(store);
        model.addImage(image);
        QVERIFY(!model.problem().isEmpty());
        QCOMPARE(model.count(), 0);
        model.add("text");
        QCOMPARE(model.problem(), QString());
        QCOMPARE(model.count(), 1);
    }

    static void changeFile(const QString &path, const QStringList &statements) {
        {
            auto database = QSqlDatabase::addDatabase("QSQLITE", "change");
            database.setDatabaseName(path);
            QVERIFY(database.open());
            for (const QString &statement : statements) {
                QSqlQuery query(database);
                QVERIFY(query.exec(statement));
            }
        }
        QSqlDatabase::removeDatabase("change");
    }

    void anImageMovedToAnotherCopyDoesNotOpen() {
        const QString path = newPath();
        {
            HistoryStore store;
            QVERIFY(store.open(path, keyOf('a')));
            QVERIFY(store.addImage(*ClipImage::check(Pictures::plain(10, 10, Qt::red))));
            QVERIFY(store.addImage(*ClipImage::check(Pictures::plain(10, 10, Qt::blue))));
        }
        changeFile(path, {"UPDATE images SET picture = (SELECT picture FROM images LIMIT 1), preview = picture"});
        HistoryStore store;
        QVERIFY(store.open(path, keyOf('a')));
        const auto clips = store.recent();
        QCOMPARE(int(store.image(clips.at(0).id).isEmpty()) + int(store.image(clips.at(1).id).isEmpty()), 1);
        QVERIFY(store.imagePreview(clips.at(0).id).isEmpty() && store.imagePreview(clips.at(1).id).isEmpty());
    }

    void anEarlierEncryptedHistoryGetsRoomForImages() {
        const QString path = newPath();
        {
            HistoryStore store;
            QVERIFY(store.open(path, keyOf('a')));
            QVERIFY(store.add("written before"));
        }
        // As Clippie 1.0.1 left it.
        changeFile(path, {"DROP TRIGGER image_goes_with_clip", "DROP TABLE images", "PRAGMA user_version = 2"});
        for (int start = 1; start <= 2; ++start) {
            HistoryStore store;
            QVERIFY(store.open(path, keyOf('a')));
            QVERIFY(store.keepsImages());
            QCOMPARE(store.recent().constLast().preview, QStringLiteral("written before"));
            QVERIFY(store.addImage(*ClipImage::check(Pictures::plain(10, 10))));
            QCOMPARE(store.recent().size(), 2);
        }
    }

    void theOldestImagesMakeRoomAndTheFileShrinks() {
        constexpr qint64 Limit = 1024 * 1024;
        const QString path = newPath();
        HistoryStore store(Limit);
        QVERIFY(store.open(path, keyOf('a')));
        QVERIFY(store.add("oldest text"));
        QStringList ids;
        for (quint32 i = 0; i < 4; ++i) {
            QVERIFY(store.addImage(*ClipImage::check(Pictures::noise(300, 300, i)))); // About 360 KB with its preview.
            ids << store.recent().constFirst().id;
        }
        const auto clips = store.recent();
        QCOMPARE(clips.constLast().preview, QStringLiteral("oldest text"));
        QCOMPARE(clips.constFirst().id, ids.constLast());
        QVERIFY(clips.size() >= 2 && clips.size() < 5);
        QVERIFY(store.image(ids.constFirst()).isEmpty());
        QVERIFY(QFileInfo(path).size() < Limit + 100 * 1024);

        // One that is too large on its own still stays, as the newest copy.
        QVERIFY(store.addImage(*ClipImage::check(Pictures::noise(700, 700, 9))));
        QCOMPARE(store.recent().size(), 1);
        const QString large = store.recent().constFirst().id;
        QVERIFY(store.removeUntil(QDateTime::currentDateTime().addDays(1)));
        QVERIFY(store.image(large).isEmpty());
        QVERIFY(QFileInfo(path).size() < 100 * 1024);
    }

    void onlyTheOwnerCanReadTheFile() {
#ifdef Q_OS_WIN
        QSKIP("Windows protects the profile folder with ACLs instead");
#endif
        const QString path = newPath();
        HistoryStore store;
        QVERIFY(store.open(path));
        constexpr auto others = QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther;
        QVERIFY(!(QFileInfo(path).permissions() & others));
    }

    void openingAnUnusablePathFails() {
        HistoryStore store;
        const QString file = newPath();
        QVERIFY(QFile(file).open(QIODevice::WriteOnly));
        QVERIFY(!store.open(file + "/history.db")); // A file cannot hold a folder.
        QVERIFY(!store.lastError().isEmpty());
        QVERIFY(!store.add("lost"));
    }

    void clearCanBeUndone() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        HistoryModel model(store, 60000);
        QAbstractItemModelTester tester(&model);
        model.add("one");
        model.add("two");
        model.clear();
        QCOMPARE(model.count(), 0);
        QVERIFY(model.canUndoClear());
        model.undoClear();
        QCOMPARE(model.count(), 2);
        QCOMPARE(model.textAt(0), QStringLiteral("two"));
    }

    void clearDeletesAfterTheWaitButKeepsNewCopies() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        HistoryModel model(store, 20);
        model.add("old");
        model.clear();
        model.add("new");
        QCOMPARE(model.count(), 1);
        QTRY_VERIFY(!model.canUndoClear());
        QCOMPARE(previews(store), QStringList("new"));
    }

    void quittingDuringTheWaitStillClears() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        {
            HistoryModel model(store, 60000);
            model.add("private");
            model.clear();
        }
        QVERIFY(store.recent().isEmpty());
    }

    void privateCopiesStayInMemoryOnly() {
        const QString path = newPath();
        const QString secret = "hunter2 😀";
        {
            HistoryStore store;
            QVERIFY(store.open(path));
            HistoryModel model(store);
            QAbstractItemModelTester tester(&model);
            QSignalSpy added(&model, &HistoryModel::added);
            model.add("one");
            model.addPrivate(secret);
            model.add("two");
            QCOMPARE(added.count(), 3);
            QCOMPARE(model.count(), 3);
            QCOMPARE(model.textAt(1), secret);
            QVERIFY(model.isPrivateAt(1) && !model.isPrivateAt(0) && !model.isPrivateAt(3));
            const QModelIndex row = model.index(1);
            QCOMPARE(row.data(HistoryModel::PreviewRole).toString(), QString());
            QCOMPARE(row.data(Qt::DisplayRole).toString(), QString());
            QCOMPARE(row.data(HistoryModel::PrivateLengthRole).toInt(), 9); // The emoji is one.

            model.addPrivate(secret);
            QCOMPARE(model.count(), 3);
            QCOMPARE(model.textAt(0), secret);
            QCOMPARE(previews(store), QStringList({"two", "one"}));

            QDirIterator files(m_directory.path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
            while (files.hasNext()) {
                QFile file(files.next());
                QVERIFY(file.open(QIODevice::ReadOnly));
                QVERIFY2(!file.readAll().contains("hunter2"), qPrintable(file.fileName()));
            }
        }
        HistoryStore reopened;
        QVERIFY(reopened.open(path));
        QCOMPARE(HistoryModel(reopened).count(), 2);
    }

    void clearingAndTurningOffRemovePrivateCopies() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        HistoryModel model(store, 20);
        model.add("old");
        model.addPrivate("hunter2");
        model.clear();
        QCOMPARE(model.count(), 0);
        model.undoClear();
        QCOMPARE(model.textAt(0), QStringLiteral("hunter2"));
        model.clear();
        model.addPrivate("hunter3");
        model.add("new");
        QTRY_VERIFY(!model.canUndoClear());
        QCOMPARE(model.count(), 2);
        QCOMPARE(model.textAt(1), QStringLiteral("hunter3"));

        model.setKeepsPrivate(false);
        model.addPrivate("hunter4");
        model.setKeepsPrivate(true);
        QCOMPARE(model.count(), 1);
        QCOMPARE(model.textAt(0), QStringLiteral("new"));
    }

    void onlySoManyPrivateCopiesAreKept() {
        HistoryStore store;
        QVERIFY(store.open(newPath()));
        HistoryModel model(store);
        for (int i = 0; i <= PrivateCopies::MaxCopies; ++i)
            model.addPrivate(QString::number(i));
        QCOMPARE(model.count(), PrivateCopies::MaxCopies);
        QCOMPARE(model.textAt(model.count() - 1), QStringLiteral("1"));
    }

    void settingsSurviveARestart() {
        const QString path = m_directory.filePath("settings.ini");
        {
            Settings settings(path);
            QVERIFY(settings.takeFirstStart());
            QCOMPARE(settings.modifiers(), QStringList({"CTRL", "ALT"}));
            settings.setBarColor("#aabbcc");
            QCOMPARE(settings.barSide(), Qt::TopEdge);
            settings.setBarSide(Qt::LeftEdge);
            settings.setAnimateCopy(false);
            QVERIFY(settings.showHints() && settings.animatePaste());
            settings.setShowHints(false);
            settings.setAnimatePaste(false);
            QCOMPARE(settings.copyStyle(), Settings::Letters);
            QCOMPARE(settings.pasteStyle(), Settings::Letters);
            settings.setPasteStyle(Settings::Card);
            settings.setLanguage("nl");
            settings.setModifiers({"ALT", "SUPER"});
            settings.setBarKey("space");
            settings.setHistoryKey("down"); // The default of the other key.
            QVERIFY(!settings.sharePrivate()); // Passwords stay here until the user decides otherwise.
            settings.setSharePrivate(true);
            QVERIFY(!settings.shareFiles());
            settings.setShareFiles(true);
            QVERIFY(settings.keepPrivate() && settings.showPrivateLength());
            settings.setKeepPrivate(false);
            settings.setShowPrivateLength(false);
            QVERIFY(!settings.copyEveryDrag());
            settings.setCopyEveryDrag(true);
        }
        Settings reopened(path);
        QVERIFY(!reopened.takeFirstStart());
        QCOMPARE(reopened.barColor(), QStringLiteral("#AABBCC"));
        QCOMPARE(reopened.barSide(), Qt::LeftEdge);
        QVERIFY(!reopened.animateCopy() && reopened.animateBar());
        QVERIFY(!reopened.showHints() && !reopened.animatePaste());
        QCOMPARE(reopened.copyStyle(), Settings::Letters);
        QCOMPARE(reopened.pasteStyle(), Settings::Card);
        QCOMPARE(reopened.language(), QStringLiteral("nl"));
        QCOMPARE(reopened.modifiers(), QStringList({"SUPER", "ALT"}));
        QCOMPARE(reopened.barKey(), QStringLiteral("Space"));
        QCOMPARE(reopened.historyKey(), QStringLiteral("Down"));
        QVERIFY(reopened.shareFiles());
        QVERIFY(reopened.sharePrivate() && reopened.copyEveryDrag());
        QVERIFY(!reopened.keepPrivate() && !reopened.showPrivateLength());
    }

    void aRequestWaitsForTheHistoryToClose() {
        BarController bar;
        bar.setClipCount(3);
        bar.toggleHistory();
        bar.setQuestionWaiting(true);
        QCOMPARE(bar.mode(), BarController::Row);
        bar.close();
        QCOMPARE(bar.mode(), BarController::Question);
        bar.setQuestionWaiting(false);
        QCOMPARE(bar.mode(), BarController::Strip);
        bar.setHovered(true);
        bar.setQuestionWaiting(false); // Nothing was waiting, so the buttons stay.
        QCOMPARE(bar.mode(), BarController::Buttons);
    }

    void unusableSettingsAreIgnored() {
        Settings settings(m_directory.filePath("other.ini"));
        QSignalSpy changed(&settings, &Settings::changed);
        settings.setBarColor("red");
        settings.setAccentColor("#12345");
        settings.setLanguage("fr");
        settings.setModifiers({"CTRL"});
        settings.setModifiers({"CTRL", "\"}) os.exit("});
        settings.setHistoryKey("1");
        settings.setHistoryKey("");
        settings.setHistoryKey("Down"); // Opens the bar.
        settings.setBarKey("v");
        settings.setBarKey("F1");
        settings.setBarKey("\"}) os.exit(");
        QCOMPARE(changed.count(), 0);
        QCOMPARE(settings.modifiers(), QStringList({"CTRL", "ALT"}));
    }

    void guessesWhereTheLettersAre() {
        const auto textOf = [](const QList<FlyingLetter> &letters) {
            QString text;
            for (const FlyingLetter &letter : letters)
                text += letter.text;
            return text;
        };
        // One row, with a drag that was not quite level.
        const auto word = LetterPlaces::over(" two 😀\n", QRectF(100, 50, 50, 8), 60);
        QCOMPARE(textOf(word), QStringLiteral("two😀"));
        QCOMPARE(word.constFirst().place, QPointF(105, 54));
        QCOMPARE(word.constLast().place, QPointF(145, 54)); // The space keeps its place.

        // Lines stay lines, also with the line breaks of Windows and an empty one between.
        const auto lines = LetterPlaces::over("abcd\r\n\r\nef", QRectF(0, 100, 40, 40), 60);
        QCOMPARE(textOf(lines), QStringLiteral("abcdef"));
        QCOMPARE(lines.at(0).place.y(), 100.0);
        QCOMPARE(lines.at(4).place.y(), 140.0);
        QCOMPARE(lines.at(4).place.x(), lines.at(0).place.x());

        // One long line that an app wrapped fills the area, and nothing outside it.
        const QRectF area(200, 300, 400, 96);
        const auto wrapped = LetterPlaces::over(QString(200, 'x'), area, 1000);
        QCOMPARE(wrapped.size(), 200);
        for (const FlyingLetter &letter : wrapped)
            QVERIFY(area.adjusted(0, 0, 0, 1).contains(letter.place));
        QCOMPARE(wrapped.constLast().place.y(), area.bottom());

        // Of a long text, letters from the start to the end.
        const auto some = LetterPlaces::over(QString(200, 'x'), area, 50);
        QCOMPARE(some.size(), 50);
        QCOMPARE(some.constLast().place.y(), area.bottom());
        QCOMPARE(LetterPlaces::over(QString(1024 * 1024, 'x'), area, 60).size(), 60);
        QCOMPARE(LetterPlaces::over(QString(5000, '\n') + "end", area, 60).size(), 3);

        // A long text in a small area does not start all over the screen.
        for (const FlyingLetter &letter : LetterPlaces::over(QString(4000, 'x'), QRectF(500, 100, 50, 100), 60))
            QVERIFY(QRectF(225, 100, 600, 101).contains(letter.place));

        const auto gathered = LetterPlaces::at("a b", {7, 8}, 60);
        QCOMPARE(gathered.size(), 2);
        QCOMPARE(gathered.at(1).place, QPointF(7, 8));
        QVERIFY(LetterPlaces::over(" \n", area, 60).isEmpty());
    }

    void knowsTheKeysByEveryName() {
        QCOMPARE(ShortcutKeys::fromQt(Qt::Key_K), QStringLiteral("K"));
        QCOMPARE(ShortcutKeys::fromQt(Qt::Key_PageUp), QStringLiteral("Page_Up"));
        for (const int unusable : {int(Qt::Key_1), int(Qt::Key_F1), int(Qt::Key_Escape), int(Qt::Key_Control), 0})
            QCOMPARE(ShortcutKeys::fromQt(unusable), QString());
        QCOMPARE(ShortcutKeys::fromHyprland("PRIOR", 0), QStringLiteral("Page_Up"));
        QCOMPARE(ShortcutKeys::fromHyprland("", 65), QStringLiteral("Space"));
        QCOMPARE(ShortcutKeys::fromHyprland("mouse:272", 0), QString());
        QCOMPARE(ShortcutKeys::hyprlandKey("K"), QStringLiteral("K"));
        QCOMPARE(ShortcutKeys::hyprlandKey("Up"), QStringLiteral("code:111"));
        QCOMPARE(ShortcutKeys::windowsKey("Down"), int(ChordTracker::DownKey));
        QCOMPARE(ShortcutKeys::windowsKey("K"), int('K'));
        QCOMPARE(ShortcutKeys::label("Down"), QStringLiteral("↓"));
    }

    void readsReleases() {
        const QByteArray digest(64, 'a');
        const auto read = [&](const QByteArray &tag, const QByteArray &sum, const QByteArray &size = "5") {
            return Release::fromGitHub("{\"tag_name\": \"" + tag + "\", \"assets\": [{\"name\": \"clippie-0.5.0.apk\"}, {\"name\": "
                                       "\"ClippieSetup-0.5.0.exe\", \"size\": " + size + ", \"digest\": \"" + sum
                                       + "\", \"browser_download_url\": \"https://example.com/setup\"}]}", ".exe");
        };
        const auto release = read("v0.5.0", "sha256:" + digest);
        QVERIFY(release);
        QCOMPARE(release->version, QVersionNumber(0, 5, 0));
        QCOMPARE(release->file, QUrl("https://example.com/setup"));
        QCOMPARE(release->sha256.toHex(), digest);
        QVERIFY(!read("nightly", "sha256:" + digest));
        QVERIFY(!read("v0.5.0-beta", "sha256:" + digest));
        QVERIFY(!read("v0.5.0", "")); // Never something that cannot be checked.
        QVERIFY(!read("v0.5.0", "sha256:aa"));
        QVERIFY(!read("v0.5.0", "sha256:" + digest, "0"));
        QVERIFY(!Release::fromGitHub(R"({"tag_name": "v0.5.0", "assets": []})", ".exe")); // Still being built.
        QVERIFY(!Release::fromGitHub("<html>", ".exe"));
    }

    void translatesToDutchAndBack() {
        Translator translator;
        translator.setLanguage("nl");
        QCOMPARE(translator.translate("", "Settings", nullptr, -1), QStringLiteral("Instellingen"));
        translator.setLanguage("en");
        QVERIFY(translator.translate("", "Settings", nullptr, -1).isNull());
    }

    // Catches a new or changed text that nobody translated, and leftovers.
    void dutchCatalogMatchesTheSources() {
        static const QRegularExpression marked(
            "(?:qsTr|\\btr|QT_TR_NOOP)\\(\"([^\"]+)\"|QT_TRANSLATE_NOOP\\(\"\\w+\", \"([^\"]+)\"");
        QSet<QString> used;
        QDirIterator files(CLIPPIE_SOURCE_DIR "/src", {"*.qml", "*.cpp", "*.h"}, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            QFile file(files.next());
            QVERIFY(file.open(QIODevice::ReadOnly));
            auto matches = marked.globalMatch(QString::fromUtf8(file.readAll()));
            while (matches.hasNext()) {
                const auto match = matches.next();
                used << (match.captured(1).isEmpty() ? match.captured(2) : match.captured(1));
            }
        }
        QFile catalog(CLIPPIE_SOURCE_DIR "/src/i18n/nl.json");
        QVERIFY(catalog.open(QIODevice::ReadOnly));
        const QJsonObject texts = QJsonDocument::fromJson(catalog.readAll()).object();
        const QStringList keys = texts.keys();
        const QSet<QString> translated(keys.begin(), keys.end());
        QCOMPARE(QStringList((used - translated).values()), QStringList());
        QCOMPARE(QStringList((translated - used).values()), QStringList());
        for (const QString &key : keys)
            for (const char *placeholder : {"%1", "%2", "%3", "%4"})
                QCOMPARE(texts.value(key).toString().count(placeholder), key.count(placeholder));
    }

    void shortcutsNeedExactlyTheirKeys() {
        using Action = ChordTracker::Action;
        const auto chord = ChordTracker::Ctrl | ChordTracker::Alt;
        ChordTracker tracker;
        QCOMPARE(tracker.press('V', {}).action, Action::None); // No keys set yet.
        tracker.setKeys(chord, 'V', ChordTracker::DownKey, {'3'});

        QCOMPARE(tracker.press('V', ChordTracker::Ctrl).action, Action::None);
        QVERIFY(!tracker.press('V', chord | ChordTracker::Shift).swallow);
        QVERIFY(!tracker.press('1', chord | ChordTracker::AltGr).swallow);
        QVERIFY(!tracker.press('3', chord).swallow); // Belongs to another program.
        QVERIFY(!tracker.press('X', chord).swallow);
        QCOMPARE(tracker.press(ChordTracker::DragKey, chord).action, Action::StartDrag);
        QCOMPARE(tracker.press(ChordTracker::DownKey, chord).action, Action::OpenBar);
        QCOMPARE(tracker.press('V', chord).action, Action::OpenHistory);
        const auto repeat = tracker.press('V', {});
        QVERIFY(repeat.swallow && repeat.action == Action::None);
        QVERIFY(tracker.release('V') && !tracker.release('V'));
    }

    void eachDigitPastesOnce() {
        using Action = ChordTracker::Action;
        const auto chord = ChordTracker::Ctrl | ChordTracker::Alt;
        ChordTracker tracker;
        tracker.setKeys(chord, 'V', ChordTracker::DownKey, {});
        QCOMPARE(tracker.press('2', chord).action, Action::Paste);
        QCOMPARE(tracker.press('2', chord).action, Action::None); // A repeat.
        QCOMPARE(tracker.press('1', chord).action, Action::Paste); // Without letting go.
        QVERIFY(tracker.release('2'));
        QCOMPARE(tracker.press('2', chord).action, Action::Paste);
    }

    void digitsShareWithTheirOwnKeys() {
        using Action = ChordTracker::Action;
        const auto chord = ChordTracker::Ctrl | ChordTracker::Alt;
        const auto shareChord = chord | ChordTracker::Shift;
        ChordTracker tracker;
        tracker.setKeys(chord, 'V', ChordTracker::DownKey, {'1'});
        QVERIFY(!tracker.press('1', shareChord).swallow); // Nobody to share with yet.
        QVERIFY(!tracker.isShareChord(shareChord) && !tracker.isShareChord({}));
        tracker.setShareKeys(shareChord, {'3'});
        QVERIFY(tracker.isShareChord(shareChord) && !tracker.isShareChord(chord) && !tracker.isChord(shareChord));
        const auto shared = tracker.press('1', shareChord); // Only taken with the other keys.
        QVERIFY(shared.swallow && shared.action == Action::Share);
        QCOMPARE(tracker.press('1', shareChord).action, Action::None); // A repeat.
        QVERIFY(tracker.release('1'));
        QCOMPARE(tracker.press('1', shareChord).action, Action::Share);
        QVERIFY(!tracker.press('3', shareChord).swallow);
        QVERIFY(!tracker.press('V', shareChord).swallow);
        QVERIFY(!tracker.press('2', shareChord | ChordTracker::AltGr).swallow);
        QCOMPARE(tracker.press('2', chord).action, Action::Paste);
    }

    void theKeysForSharingAreNeverThoseForPasting() {
        const QString path = m_directory.filePath("share.ini");
        const QStringList usual{"CTRL", "ALT", "SHIFT"}, other{"SUPER", "CTRL", "ALT"};
        {
            Settings settings(path);
            QCOMPARE(settings.shareModifiers(), usual);
            settings.setShareModifiers({"ALT", "CTRL"}); // Those paste.
            settings.setShareModifiers({"SHIFT"});
            QCOMPARE(settings.shareModifiers(), usual);
            settings.setModifiers(usual);
            QCOMPARE(settings.shareModifiers(), other); // They made way.
        }
        {
            Settings settings(path);
            QCOMPARE(settings.modifiers(), usual);
            QCOMPARE(settings.shareModifiers(), other);
            settings.setShareModifiers({"SHIFT", "SUPER"});
        }
        QCOMPARE(Settings(path).shareModifiers(), QStringList({"SUPER", "SHIFT"}));

        // Chosen in a Clippie that knew nothing of sharing.
        QSettings(m_directory.filePath("older.ini"), QSettings::IniFormat).setValue("modifiers", usual);
        QCOMPARE(Settings(m_directory.filePath("older.ini")).shareModifiers(), other);
    }

    void aQuestionWaitsForSharingToo() {
        BarController bar;
        bar.openShare();
        bar.setQuestionWaiting(true);
        QCOMPARE(bar.mode(), BarController::Share);
        QVERIFY(!bar.browsing());
        bar.close();
        QCOMPARE(bar.mode(), BarController::Question);
    }

    void hoverOpensAndLeavingCloses() {
        BarController bar(10);
        bar.setHovered(true);
        QCOMPARE(bar.mode(), BarController::Buttons);
        bar.setHovered(false);
        bar.setHovered(true);
        QTest::qWait(30);
        QCOMPARE(bar.mode(), BarController::Buttons); // A brief slip does not close it.
        bar.setHovered(false);
        QTRY_COMPARE(bar.mode(), BarController::Strip);
    }

    void theShortcutOpensAndClosesTheButtons() {
        BarController bar(10);
        bar.toggleButtons();
        QCOMPARE(bar.mode(), BarController::Buttons);
        QCOMPARE(bar.activeButton(), int(BarController::HistoryButton)); // Ready for the arrow keys.
        bar.toggleButtons();
        QCOMPARE(bar.mode(), BarController::Strip);

        bar.setHovered(true);
        bar.setHovered(false);
        bar.toggleButtons(); // Asked for, so the pointer that just left does not close it.
        QTest::qWait(30);
        QCOMPARE(bar.mode(), BarController::Buttons);
        QCOMPARE(bar.activeButton(), int(BarController::HistoryButton));
        bar.toggleHistory();
        bar.toggleButtons();
        QCOMPARE(bar.mode(), BarController::Buttons);

        bar.close();
        bar.setQuestionWaiting(true);
        bar.toggleButtons();
        bar.setHovered(false);
        QTRY_COMPARE(bar.mode(), BarController::Question); // It still needs an answer.
    }

    void leavingDoesNotCloseTheHistory() {
        BarController bar(5);
        bar.setHovered(true);
        bar.toggleHistory();
        bar.setHovered(false);
        QTest::qWait(30);
        QCOMPARE(bar.mode(), BarController::Row);
    }

    void arrowsWalkThroughTheModes() {
        BarController bar;
        bar.setClipCount(12);
        bar.toggleHistory();
        QCOMPARE(bar.mode(), BarController::Row);
        bar.moveDown();
        QCOMPARE(bar.mode(), BarController::Grid);
        bar.moveDown();
        QCOMPARE(bar.selected(), 5);
        bar.moveDown();
        bar.moveDown();
        QCOMPARE(bar.selected(), 11); // Stops at the last copy.
        bar.moveUp();
        bar.moveUp();
        QCOMPARE(bar.selected(), 1);
        bar.moveUp();
        QCOMPARE(bar.mode(), BarController::Row);
        bar.moveUp();
        QCOMPARE(bar.mode(), BarController::Strip);
    }

    void arrowsFollowTheSideOfTheBar_data() {
        QTest::addColumn<Qt::Edge>("side");
        QTest::addColumn<Qt::Edge>("away");
        QTest::addColumn<Qt::Edge>("next");
        QTest::addColumn<Qt::Edge>("previous");
        QTest::newRow("top") << Qt::TopEdge << Qt::BottomEdge << Qt::RightEdge << Qt::LeftEdge;
        QTest::newRow("bottom") << Qt::BottomEdge << Qt::TopEdge << Qt::RightEdge << Qt::LeftEdge;
        QTest::newRow("left") << Qt::LeftEdge << Qt::RightEdge << Qt::BottomEdge << Qt::TopEdge;
        QTest::newRow("right") << Qt::RightEdge << Qt::LeftEdge << Qt::BottomEdge << Qt::TopEdge;
    }

    void arrowsFollowTheSideOfTheBar() {
        QFETCH(Qt::Edge, side);
        QFETCH(Qt::Edge, away);
        QFETCH(Qt::Edge, next);
        QFETCH(Qt::Edge, previous);
        BarController bar;
        const auto press = [&bar](Qt::Edge arrow) {
            if (arrow == Qt::LeftEdge)
                bar.moveLeft();
            else if (arrow == Qt::RightEdge)
                bar.moveRight();
            else if (arrow == Qt::TopEdge)
                bar.moveUp();
            else
                bar.moveDown();
        };
        bar.setClipCount(12);
        bar.setSide(side);
        QCOMPARE(bar.usedArrows(), Qt::Edges(away) | next | previous); // The app keeps the fourth.

        bar.setHovered(true);
        press(next);
        QCOMPARE(bar.activeButton(), int(BarController::PauseButton));
        press(previous);
        press(away);
        QCOMPARE(bar.mode(), BarController::Row);
        press(next);
        QCOMPARE(bar.selected(), 1);
        press(away);
        press(away);
        QCOMPARE(bar.mode(), BarController::Grid);
        QCOMPARE(bar.selected(), 6);
        press(previous);
        press(side);
        QCOMPARE(bar.selected(), 0);
        press(side);
        QCOMPARE(bar.mode(), BarController::Row);
        press(side);
        QCOMPARE(bar.mode(), BarController::Strip);
    }

    void movingTheBarClosesIt() {
        BarController bar;
        bar.setHovered(true);
        bar.setSide(Qt::TopEdge); // Where it is already.
        QCOMPARE(bar.mode(), BarController::Buttons);
        bar.setSide(Qt::LeftEdge);
        QCOMPARE(bar.mode(), BarController::Strip);
    }

    void arrowsMoveAlongTheButtons() {
        BarController bar;
        bar.setHovered(true);
        QCOMPARE(bar.activeButton(), -1);
        bar.moveLeft();
        QCOMPARE(bar.activeButton(), int(BarController::HistoryButton));
        bar.moveRight();
        bar.moveRight();
        QCOMPARE(bar.activeButton(), int(BarController::ClearButton));
        bar.moveDown();
        QCOMPARE(bar.mode(), BarController::Buttons); // Clears nothing.
        bar.moveRight();
        bar.moveRight();
        QCOMPARE(bar.activeButton(), int(BarController::SettingsButton));
        QSignalSpy settings(&bar, &BarController::settingsRequested);
        bar.moveDown();
        QCOMPARE(settings.count(), 1);
        QCOMPARE(bar.mode(), BarController::Strip);

        bar.setHovered(true);
        QCOMPARE(bar.activeButton(), -1);
        bar.moveDown();
        QCOMPARE(bar.mode(), BarController::Row);
        bar.moveDown();
        QCOMPARE(bar.mode(), BarController::Grid);
    }

    void arrowsAreCaughtOnlyWhenAsked() {
        using Action = ChordTracker::Action;
        ChordTracker tracker;
        tracker.setKeys(ChordTracker::Ctrl | ChordTracker::Alt, 'V', ChordTracker::DownKey, {});
        QVERIFY(!tracker.press(ChordTracker::DownKey, {}).swallow);
        tracker.setCaughtArrows(Qt::LeftEdge | Qt::RightEdge | Qt::BottomEdge);
        for (int repeat = 0; repeat < 2; ++repeat)
            QCOMPARE(tracker.press(ChordTracker::LeftKey, {}).action, Action::MoveInBar);
        QVERIFY(!tracker.press(ChordTracker::RightKey, ChordTracker::Shift).swallow);
        QVERIFY(!tracker.press(ChordTracker::UpKey, {}).swallow); // Not one of those asked for.
        QVERIFY(!tracker.press('A', {}).swallow);
        tracker.setCaughtArrows({});
        QVERIFY(tracker.release(ChordTracker::LeftKey)); // The app never saw it go down.
        QVERIFY(!tracker.press(ChordTracker::LeftKey, {}).swallow);

        tracker.setCaughtArrows(Qt::LeftEdge | Qt::RightEdge | Qt::BottomEdge); // While the user holds the key to scroll.
        QVERIFY(!tracker.press(ChordTracker::DownKey, {}, true).swallow);
        QVERIFY(!tracker.release(ChordTracker::DownKey));
        QVERIFY(tracker.press(ChordTracker::DownKey, {}).swallow);
    }

    void selectionStaysInRange() {
        BarController bar;
        bar.setClipCount(2);
        bar.toggleHistory();
        bar.moveLeft();
        QCOMPARE(bar.selected(), 0);
        bar.moveRight();
        bar.moveRight();
        QCOMPARE(bar.selected(), 1);
        bar.setClipCount(1);
        QCOMPARE(bar.selected(), 0);
    }

    void choosingReportsTheCopyAndCloses() {
        BarController bar;
        QSignalSpy chosen(&bar, &BarController::chosen);
        bar.toggleHistory();
        bar.chooseSelected();
        QCOMPARE(chosen.count(), 0); // Nothing saved yet.
        bar.setClipCount(3);
        bar.moveRight();
        bar.chooseSelected();
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen.at(0).at(0).toInt(), 1);
        QCOMPARE(bar.mode(), BarController::Strip);
    }
};

QTEST_GUILESS_MAIN(CoreTests)
#include "core_tests.moc"
