#include <QCborMap>
#include <QFileInfo>
#include <QSignalSpy>
#include <QSslSocket>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

#include "clipboard_monitor.h"
#include "device_sync.h"
#include "pairing_code.h"
#include "peer_connection.h"

// Two or three Clippies in one process, talking over real encrypted
// connections on this computer. Only finding each other is done by hand.
class SyncTests : public QObject {
    Q_OBJECT

private:
    struct Computer {
        QTemporaryDir folder;
        QString name;
        std::unique_ptr<DeviceSync> sync;
        std::unique_ptr<QSignalSpy> copies;

        explicit Computer(const QString &computerName) : name(computerName) { start(); }
        void start() {
            sync = std::make_unique<DeviceSync>(DeviceSync::Options{folder.path(), name, 0, false});
            sync->setDiscoverable(true);
            copies = std::make_unique<QSignalSpy>(sync.get(), &DeviceSync::copyReceived);
        }
        void stop() {
            copies.reset();
            sync.reset();
        }
        FoundDevice asFound() const { return {sync->id(), name, QHostAddress::LocalHost, sync->port()}; }
        QVariant yours(int role) const {
            return sync->yours()->count() ? sync->yours()->data(sync->yours()->index(0), role) : QVariant();
        }
        bool connected() const { return yours(DeviceList::StatusRole) == QVariant(int(DeviceList::Connected)); }
        QStringList received() const {
            QStringList texts;
            for (const auto &copy : *copies)
                texts << copy.at(0).toString();
            return texts;
        }
    };

    static void ask(Computer &from, Computer &to) {
        from.sync->deviceFound(to.asFound());
        from.sync->add(to.sync->id());
        QTRY_COMPARE(to.sync->requestName(), from.name);
        QTRY_VERIFY(!from.sync->pairingCode().isEmpty());
    }
    static void pair(Computer &a, Computer &b) {
        ask(a, b);
        b.sync->acceptRequest();
        QTRY_VERIFY(a.connected() && b.connected());
    }

private slots:
    void usesOpenSsl() { QCOMPARE(QSslSocket::activeBackend(), QStringLiteral("openssl")); }

    void identityStaysTheSameAndPrivate() {
        QTemporaryDir folder;
        const QString path = folder.filePath("new/device.pem");
        const auto first = DeviceIdentity::loadOrCreate(path);
        QVERIFY(first.isValid() && DeviceIdentity::isId(first.id()));
        QCOMPARE(DeviceIdentity::loadOrCreate(path).id(), first.id());
        QVERIFY(DeviceIdentity::loadOrCreate(folder.filePath("other.pem")).id() != first.id());
#ifndef Q_OS_WIN
        QVERIFY(!(QFileInfo(path).permissions() & (QFile::ReadGroup | QFile::ReadOther)));
#endif
        QFile broken(path);
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("not a key");
        broken.close();
        QVERIFY(DeviceIdentity::loadOrCreate(path).isValid());
    }

    void codesDependOnEveryPart() {
        const PairingCode::Side a{"a", "1"}, b{"b", "2"};
        const QString code = PairingCode::codeFor(a, b);
        QCOMPARE(code.size(), 7);
        QCOMPARE(PairingCode::codeFor(a, b), code);
        QVERIFY(PairingCode::codeFor(b, a) != code);
        QVERIFY(PairingCode::codeFor(a, {"b", "3"}) != code);
        QVERIFY(PairingCode::randomNumber() != PairingCode::randomNumber());
        QCOMPARE(PairingCode::commitment("1").size(), PairingCode::NumberSize);
    }

    void packetsAreCheckedAndNamesCleaned() {
        const QString id(64, 'a');
        bool asks = false;
        const auto found = DeviceFinder::readPacket(DeviceFinder::packetFor({id, "Wiz\n<b>", {}, 5}, true), &asks);
        QCOMPARE(found.id, id);
        QCOMPARE(found.name, QStringLiteral("Wiz<b>"));
        QVERIFY(asks && found.port == 5);
        QCOMPARE(DeviceFinder::cleanName(QString(500, 'x')).size(), DeviceFinder::LongestName);
        for (const QByteArray &bad : {QByteArray("no json"), QByteArray(5000, 'x'), DeviceFinder::packetFor({"short", "x", {}, 5}, false),
                                      DeviceFinder::packetFor({id, "x", {}, 0}, false)})
            QVERIFY(DeviceFinder::readPacket(bad).id.isEmpty());
    }

    void devicesFindEachOtherOnTheNetwork() {
        DeviceFinder a(47999), b(47999);
        a.setName("a");
        b.setName("b");
        QSignalSpy foundByA(&a, &DeviceFinder::found), foundByB(&b, &DeviceFinder::found);
        QVERIFY(a.start(QString(64, 'a'), 1111) && b.start(QString(64, 'b'), 2222));
        a.callOut();
        QTRY_VERIFY(!foundByA.isEmpty() && !foundByB.isEmpty());
        QCOMPARE(foundByA.at(0).at(0).value<FoundDevice>().port, 2222);
        QCOMPARE(foundByB.at(0).at(0).value<FoundDevice>().name, QStringLiteral("a"));
    }

    void acceptingMakesBothDevicesYours() {
        Computer orko("Orko"), wiz("Wiz");
        ask(orko, wiz);
        QCOMPARE(orko.sync->pairingCode(), wiz.sync->pairingCode());
        QCOMPARE(orko.sync->askedId(), wiz.sync->id());
        QCOMPARE(orko.sync->yours()->count() + wiz.sync->yours()->count(), 0); // Nothing before the yes.
        wiz.sync->acceptRequest();
        QTRY_VERIFY(orko.connected() && wiz.connected());
        QCOMPARE(orko.yours(DeviceList::NameRole).toString(), QStringLiteral("Wiz"));
        QCOMPARE(orko.sync->nearby()->count(), 0);
        QVERIFY(orko.yours(DeviceList::SyncRole).toBool() && orko.sync->askedId().isEmpty());

        const QString large(ClipboardMonitor::MaxTextLength, QChar(0x20AC));
        orko.sync->share("from orko");
        orko.sync->share(large);
        wiz.sync->share("from wiz é😀");
        QTRY_COMPARE(wiz.received(), QStringList({"from orko", large}));
        QTRY_COMPARE(orko.received(), QStringList("from wiz é😀"));
        QVERIFY(!wiz.copies->at(0).at(1).toBool());
    }

    void decliningSharesNothing() {
        Computer orko("Orko"), wiz("Wiz");
        ask(orko, wiz);
        orko.sync->share("secret");
        wiz.sync->declineRequest();
        QTRY_VERIFY(orko.sync->problem().contains("Wiz did not accept"));
        QVERIFY(wiz.sync->requestName().isEmpty() && orko.sync->askedId().isEmpty());
        QCOMPARE(orko.sync->yours()->count() + wiz.sync->yours()->count(), 0);

        orko.sync->add(wiz.sync->id()); // Asking again right away does not bother Wiz.
        QTRY_VERIFY(orko.sync->askedId().isEmpty());
        QVERIFY(wiz.sync->requestName().isEmpty());
        QCOMPARE(wiz.copies->count(), 0);
    }

    void cancellingTakesTheRequestAway() {
        Computer orko("Orko"), wiz("Wiz");
        ask(orko, wiz);
        orko.sync->cancelAdding();
        QTRY_VERIFY(wiz.sync->requestName().isEmpty());
        wiz.sync->acceptRequest();
        QCOMPARE(wiz.sync->yours()->count(), 0);
    }

    void anUnreachableDeviceIsReported() {
        Computer orko("Orko"), wiz("Wiz");
        FoundDevice gone = wiz.asFound();
        wiz.stop();
        orko.sync->deviceFound(gone);
        orko.sync->add(gone.id);
        QTRY_VERIFY(orko.sync->problem().contains("Wiz could not be reached"));
    }

    void theSwitchStopsBothDirections() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        wiz.sync->setSync(orko.sync->id(), false);
        QTRY_COMPARE(orko.yours(DeviceList::StatusRole).toInt(), int(DeviceList::TurnedOffThere));
        orko.sync->share("one");
        wiz.sync->share("two");
        QTest::qWait(200);
        QCOMPARE(orko.copies->count() + wiz.copies->count(), 0);
        wiz.sync->setSync(orko.sync->id(), true);
        QTRY_VERIFY(orko.connected());
        orko.sync->share("three");
        QTRY_COMPARE(wiz.received(), QStringList("three"));
    }

    void devicesAreRememberedAndMissedCopiesArriveLate() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
#ifndef Q_OS_WIN
        const auto permissions = QFileInfo(orko.folder.filePath("devices.ini")).permissions();
        QVERIFY(permissions & QFile::ReadOwner && !(permissions & (QFile::ReadGroup | QFile::ReadOther)));
#endif
        wiz.stop();
        QTRY_VERIFY(!orko.connected());
        for (int i = 1; i <= DeviceSync::MostWaitingCopies + 1; ++i)
            orko.sync->share(QString::number(i));
        wiz.start();
        QCOMPARE(wiz.sync->yours()->count(), 1);
        orko.sync->deviceFound(wiz.asFound());
        QTRY_VERIFY(orko.connected() && wiz.connected());
        QTRY_COMPARE(wiz.copies->count(), DeviceSync::MostWaitingCopies);
        QCOMPARE(wiz.received().first(), QStringLiteral("2"));
        QVERIFY(wiz.copies->at(0).at(1).toBool());
    }

    void clearedCopiesAreNotSentLater() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        wiz.stop();
        QTRY_VERIFY(!orko.connected());
        orko.sync->share("cleared");
        orko.sync->forgetWaitingCopies();
        wiz.start();
        orko.sync->deviceFound(wiz.asFound());
        QTRY_VERIFY(orko.connected());
        QTest::qWait(200);
        QCOMPARE(wiz.copies->count(), 0);
    }

    void callingEachOtherAtOnceLeavesOneConnection() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        for (int round = 0; round < 5; ++round) {
            orko.stop();
            wiz.stop();
            orko.start();
            wiz.start();
            orko.sync->deviceFound(wiz.asFound());
            wiz.sync->deviceFound(orko.asFound());
            QTRY_VERIFY(orko.connected() && wiz.connected());
            QTRY_COMPARE(orko.sync->findChildren<PeerConnection *>().size(), 1);
            QTRY_COMPARE(wiz.sync->findChildren<PeerConnection *>().size(), 1);
            QVERIFY(orko.connected() && wiz.connected());
            orko.sync->share("hello");
            wiz.sync->share("hello back");
            QTRY_COMPARE(wiz.received(), QStringList("hello"));
            QTRY_COMPARE(orko.received(), QStringList("hello back"));
        }
    }

    void removingWorksOnBothSides() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        orko.sync->remove(wiz.sync->id());
        QCOMPARE(orko.sync->yours()->count(), 0);
        QTRY_COMPARE(wiz.sync->yours()->count(), 0);
        pair(orko, wiz); // And it can come back.
    }

    void removingAnAbsentDeviceIsNoticedLater() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        wiz.stop();
        orko.sync->remove(orko.yours(DeviceList::DeviceIdRole).toString());
        wiz.start();
        wiz.sync->deviceFound(orko.asFound());
        QTRY_COMPARE(wiz.sync->yours()->count(), 0);
        wiz.sync->share("not for orko");
        QCOMPARE(orko.copies->count(), 0);
    }

    // Someone who claims to be Wiz at Wiz's address does not have Wiz's key.
    void anImpostorGetsNothing() {
        Computer orko("Orko"), wiz("Wiz"), impostor("Wiz");
        pair(orko, wiz);
        const QString wizId = wiz.sync->id();
        wiz.stop();
        QTRY_VERIFY(!orko.connected());
        orko.sync->share("private");
        FoundDevice pretending = impostor.asFound();
        pretending.id = wizId;
        orko.sync->deviceFound(pretending);
        QTest::qWait(500);
        QVERIFY(!orko.connected());
        QCOMPARE(impostor.copies->count(), 0);
        QCOMPARE(orko.sync->yours()->count(), 1);

        // Nor may a stranger simply start sending.
        impostor.sync->deviceFound(orko.asFound());
        QTemporaryDir folder;
        const auto identity = DeviceIdentity::loadOrCreate(folder.filePath("device.pem"));
        PeerConnection stranger(identity);
        QSignalSpy secured(&stranger, &PeerConnection::secured), closed(&stranger, &PeerConnection::closed);
        stranger.connectTo(QHostAddress::LocalHost, orko.sync->port());
        QTRY_COMPARE(secured.count(), 1);
        stranger.send({{"type", "copy"}, {"value", "planted"}, {"sequence", 1}});
        QTRY_COMPARE(closed.count(), 1);
        QCOMPARE(orko.copies->count(), 0);
    }

    void strangersCannotFloodOrSpeakPlainly() {
        Computer orko("Orko");
        QTemporaryDir folder;
        const auto identity = DeviceIdentity::loadOrCreate(folder.filePath("device.pem"));
        PeerConnection stranger(identity);
        QSignalSpy secured(&stranger, &PeerConnection::secured), closed(&stranger, &PeerConnection::closed);
        stranger.connectTo(QHostAddress::LocalHost, orko.sync->port());
        QTRY_COMPARE(secured.count(), 1);
        stranger.send({{"type", "hello"}, {"version", 1}, {"name", QString(PeerConnection::LargestFromStranger, 'x')}});
        QTRY_COMPARE(closed.count(), 1);

        QTcpSocket plain;
        plain.connectToHost(QHostAddress::LocalHost, orko.sync->port());
        QVERIFY(plain.waitForConnected());
        plain.write("GET / HTTP/1.1\r\n\r\n");
        QTRY_COMPARE(plain.state(), QAbstractSocket::UnconnectedState);
    }

    void hiddenDevicesStayOffTheNetwork() {
        Computer orko("Orko"), wiz("Wiz");
        QVERIFY(orko.sync->port() != 0);
        orko.sync->setDiscoverable(false);
        QCOMPARE(orko.sync->port(), 0);
        orko.sync->setDiscoverable(true);
        pair(orko, wiz);
        orko.sync->setDiscoverable(false);
        QVERIFY(orko.sync->port() != 0); // Its own devices still reach it.
        QVERIFY(orko.connected());
    }
};

QTEST_GUILESS_MAIN(SyncTests)
#include "sync_tests.moc"
