#include <QCborMap>
#include <QFileInfo>
#include <QSignalSpy>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUdpSocket>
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
        DeviceKind::Kind kind;
        std::unique_ptr<DeviceSync> sync;
        std::unique_ptr<QSignalSpy> copies;

        explicit Computer(const QString &computerName, DeviceKind::Kind computerKind = DeviceKind::Unknown)
            : name(computerName), kind(computerKind) { start(); }
        void start() {
            sync = std::make_unique<DeviceSync>(DeviceSync::Options{folder.path(), name, 0, false, kind});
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
        QTRY_VERIFY(a.sync->confirming());
        a.sync->confirmAdding();
        QTRY_VERIFY(a.connected() && b.connected());
    }

    // Speaks the protocol by hand, to do what a real Clippie never would.
    class Attacker : public QTcpServer {
    public:
        QTemporaryDir folder;
        DeviceIdentity identity = DeviceIdentity::loadOrCreate(folder.filePath("device.pem"));
        std::function<void(PeerConnection &)> onSecured;
        std::function<void(PeerConnection &, const QCborMap &)> onMessage = [](auto &, const auto &) {};
        QStringList messages;

        Attacker() { listen(QHostAddress::LocalHost); }
        FoundDevice asFound(const QString &name) const { return {identity.id(), name, QHostAddress::LocalHost, serverPort()}; }
        static QCborMap hello() { return {{"type", "hello"}, {"version", 1}, {"name", "Wiz"}, {"known", false}}; }

    protected:
        void incomingConnection(qintptr descriptor) override {
            auto *connection = new PeerConnection(identity, this);
            connect(connection, &PeerConnection::secured, this, [this, connection] { onSecured(*connection); });
            connect(connection, &PeerConnection::received, this, [this, connection](const QCborMap &message) {
                messages << message.value("type").toString();
                onMessage(*connection, message);
            });
            connection->accept(descriptor);
        }
    };

    // Passes everything on, until the network seems to vanish: nothing arrives any
    // more, but nobody is told that the connection is gone.
    class Network : public QTcpServer {
    public:
        explicit Network(quint16 target) : m_target(target) { listen(QHostAddress::LocalHost); }
        // The answer still gets through, and nothing after it.
        void stopAfterAnswer() { m_stopsAfterAnswer = true; }
        void setWorking(bool working) {
            m_working = working;
            for (const auto &way : std::as_const(m_ways))
                pass(way.first, way.second);
        }

    protected:
        void incomingConnection(qintptr descriptor) override {
            auto *caller = new QTcpSocket(this), *called = new QTcpSocket(this);
            caller->setSocketDescriptor(descriptor);
            called->connectToHost(QHostAddress::LocalHost, m_target);
            join(caller, called);
            join(called, caller);
            connect(called, &QTcpSocket::readyRead, this, [this] {
                if (std::exchange(m_stopsAfterAnswer, false))
                    m_working = false;
            });
        }

    private:
        void join(QTcpSocket *from, QTcpSocket *to) {
            m_ways << std::pair(from, to);
            connect(from, &QTcpSocket::readyRead, this, [this, from, to] { pass(from, to); });
            connect(from, &QTcpSocket::disconnected, to, &QTcpSocket::disconnectFromHost);
        }
        void pass(QTcpSocket *from, QTcpSocket *to) {
            if (m_working && from->bytesAvailable())
                to->write(from->readAll());
        }
        quint16 m_target;
        bool m_working = true;
        bool m_stopsAfterAnswer = false;
        QList<std::pair<QTcpSocket *, QTcpSocket *>> m_ways;
    };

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
        const auto found = DeviceFinder::readPacket(DeviceFinder::packetFor({id, "Wiz\n%1<b>", {}, 5, DeviceKind::Laptop, Qt::LeftEdge, "#3FB97F"}, true), &asks);
        QCOMPARE(found.id, id);
        QCOMPARE(found.name, QStringLiteral("Wiz1<b>"));
        QVERIFY(asks && found.port == 5);
        QCOMPARE(found.kind, DeviceKind::Laptop);
        QCOMPARE(found.barSide, Qt::LeftEdge);
        QCOMPARE(found.accent, QStringLiteral("#3FB97F"));
        const QByteArray hidden = DeviceFinder::packetFor({id, "", {}, 5, DeviceKind::Laptop, Qt::LeftEdge, "#3FB97F"}, true);
        QVERIFY(!hidden.contains("laptop") && !hidden.contains("left") && !hidden.contains("3FB97F"));
        // An older Clippie says nothing about its bar, which is at the top.
        QCOMPARE(DeviceFinder::readPacket(hidden).barSide, Qt::TopEdge);
        QVERIFY(DeviceFinder::readPacket(hidden).accent.isEmpty());
        // Only a plain color gets through.
        QVERIFY(DeviceFinder::readPacket(DeviceFinder::packetFor({id, "x", {}, 5, DeviceKind::Laptop, Qt::TopEdge, "red"}, false)).accent.isEmpty());
        QCOMPARE(DeviceKind::fromName("toaster"), DeviceKind::Unknown);
        QCOMPARE(DeviceFinder::cleanName(QString(500, 'x')).size(), DeviceFinder::LongestName);
        for (const QByteArray &bad : {QByteArray("no json"), QByteArray(5000, 'x'), DeviceFinder::packetFor({"short", "x", {}, 5}, false),
                                      DeviceFinder::packetFor({id, "x", {}, 0}, false)})
            QVERIFY(DeviceFinder::readPacket(bad).id.isEmpty());
    }

    // It would stand still for as long as they keep coming.
    void aFloodOfPacketsLeavesTheInterfaceAlone() {
        constexpr quint16 port = 47997;
        DeviceFinder finder(port);
        QVERIFY(finder.start(QString(64, 'a'), 1111));
        const QByteArray packet = DeviceFinder::packetFor({QString(64, 'b'), "b", {}, 5}, false);
        QUdpSocket flood;
        // As many as one sees when more keep arriving than it can handle.
        connect(&finder, &DeviceFinder::found, this, [&] { flood.writeDatagram(packet, QHostAddress::LocalHost, port); });
        QSignalSpy found(&finder, &DeviceFinder::found);
        bool isOver = false;
        QTimer::singleShot(500, this, [&] { isOver = true; });
        for (int i = 0; i < 100; ++i)
            flood.writeDatagram(packet, QHostAddress::LocalHost, port);
        QElapsedTimer time;
        qint64 longest = 0;
        while (!isOver) {
            time.start();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 0);
            longest = std::max(longest, time.elapsed());
            QVERIFY(found.count() < 1000);
        }
        QVERIFY(found.count() > 50); // It goes on with the rest later.
        QVERIFY2(longest < 200, qPrintable(QString::number(longest)));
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
        Computer orko("Orko", DeviceKind::Laptop), wiz("Wiz", DeviceKind::Desktop);
        ask(orko, wiz);
        QCOMPARE(orko.sync->pairingCode(), wiz.sync->pairingCode());
        QCOMPARE(orko.sync->askedId(), wiz.sync->id());
        QCOMPARE(orko.sync->yours()->count() + wiz.sync->yours()->count(), 0); // Nothing before the yes.
        orko.sync->confirmAdding(); // Not before the other side accepted.
        wiz.sync->acceptRequest();
        QVERIFY(wiz.sync->requestName().isEmpty());
        QTRY_VERIFY(orko.sync->confirming());
        QCOMPARE(orko.sync->yours()->count() + wiz.sync->yours()->count(), 0); // Both have to agree.
        orko.sync->search();
        QCOMPARE(orko.sync->nearby()->count(), 1); // Still there to confirm.
        orko.sync->confirmAdding();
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
        // The sender's kind comes along, also from the side that accepted.
        QCOMPARE(wiz.copies->at(0).at(2).value<DeviceKind::Kind>(), DeviceKind::Laptop);
        QCOMPARE(orko.copies->at(0).at(2).value<DeviceKind::Kind>(), DeviceKind::Desktop);
    }

    void devicesTellWhereTheirBarIs() {
        Computer orko("Orko"), wiz("Wiz");
        orko.sync->setBarSide(Qt::LeftEdge);
        pair(orko, wiz);
        QTRY_COMPARE(wiz.yours(DeviceList::BarSideRole).toInt(), int(Qt::LeftEdge));
        QCOMPARE(orko.yours(DeviceList::BarSideRole).toInt(), int(Qt::TopEdge));
        orko.sync->setBarSide(Qt::BottomEdge); // Moved while connected.
        QTRY_COMPARE(wiz.yours(DeviceList::BarSideRole).toInt(), int(Qt::BottomEdge));
        orko.sync->share("from the bottom");
        QTRY_COMPARE(wiz.copies->count(), 1);
        QCOMPARE(wiz.copies->at(0).at(3).value<Qt::Edge>(), Qt::BottomEdge);

        // Moved while away: the last known place until it is back.
        wiz.stop();
        QTRY_VERIFY(!orko.connected());
        orko.sync->setBarSide(Qt::RightEdge);
        wiz.start();
        QCOMPARE(wiz.yours(DeviceList::BarSideRole).toInt(), int(Qt::BottomEdge));
        orko.sync->deviceFound(wiz.asFound());
        QTRY_COMPARE(wiz.yours(DeviceList::BarSideRole).toInt(), int(Qt::RightEdge));
    }

    void devicesTellTheirColor() {
        Computer orko("Orko"), wiz("Wiz");
        orko.sync->setAccent("#3FB97F");
        pair(orko, wiz);
        QTRY_COMPARE(wiz.yours(DeviceList::AccentRole).toString(), QStringLiteral("#3FB97F"));
        QCOMPARE(orko.yours(DeviceList::AccentRole).toString(), QString()); // Wiz told none.
        orko.sync->setAccent("#E85D9E"); // Changed while connected.
        QTRY_COMPARE(wiz.yours(DeviceList::AccentRole).toString(), QStringLiteral("#E85D9E"));
        orko.sync->share("in pink");
        QTRY_COMPARE(wiz.copies->count(), 1);
        QCOMPARE(wiz.copies->at(0).at(4).toString(), QStringLiteral("#E85D9E"));

        // Known at once after a restart, and other text is no color.
        wiz.stop();
        QTRY_VERIFY(!orko.connected());
        wiz.start();
        QCOMPARE(wiz.yours(DeviceList::AccentRole).toString(), QStringLiteral("#E85D9E"));
        orko.sync->setAccent("red");
        orko.sync->deviceFound(wiz.asFound());
        QTRY_COMPARE(wiz.yours(DeviceList::AccentRole).toString(), QString());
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

        orko.sync->add(wiz.sync->id()); // Nor can the question be brought back over and over.
        QTRY_VERIFY(orko.sync->askedId().isEmpty());
        QVERIFY(wiz.sync->requestName().isEmpty());
    }

    void cancellingAfterTheAcceptAddsNothing() {
        Computer orko("Orko"), wiz("Wiz");
        ask(orko, wiz);
        wiz.sync->acceptRequest();
        QTRY_VERIFY(orko.sync->confirming());
        orko.sync->cancelAdding();
        QTRY_VERIFY(wiz.sync->problem().contains("Orko did not answer"));
        QCOMPARE(orko.sync->yours()->count() + wiz.sync->yours()->count(), 0);
    }

    void aDeviceLostAfterItsAcceptIsNotCalledARefusal() {
        Computer orko("Orko"), wiz("Wiz");
        ask(orko, wiz);
        wiz.sync->acceptRequest();
        QTRY_VERIFY(orko.sync->confirming());
        wiz.sync.reset();
        QTRY_VERIFY(!orko.sync->confirming());
        QVERIFY(orko.sync->problem().contains("Wiz did not answer"));
        QCOMPARE(orko.sync->yours()->count(), 0);
    }

    void privateCopiesGoOnlyWhereTheyMay() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        QSignalSpy secrets(wiz.sync.get(), &DeviceSync::privateCopyReceived);
        orko.sync->sharePrivate("hunter2");
        QTRY_COMPARE(secrets.count(), 1);
        QCOMPARE(secrets.at(0).at(0).toString(), QStringLiteral("hunter2"));

        orko.sync->setSharesPrivate(wiz.sync->id(), false);
        orko.sync->sharePrivate("hunter3");
        orko.sync->share("public");
        QTRY_COMPARE(wiz.received(), QStringList("public")); // Sent later, so hunter3 would be here.
        QCOMPARE(secrets.count(), 1);
        orko.stop();
        orko.start();
        QCOMPARE(orko.yours(DeviceList::SharesPrivateRole), QVariant(false));

        // Turning sync off on the other side covers private copies as well.
        orko.sync->setSharesPrivate(wiz.sync->id(), true);
        orko.sync->deviceFound(wiz.asFound());
        QTRY_VERIFY(orko.connected() && wiz.connected());
        wiz.sync->setSync(orko.sync->id(), false);
        QTRY_VERIFY(!orko.connected());
        orko.sync->sharePrivate("hunter4");
        wiz.sync->setSync(orko.sync->id(), true);
        QTRY_VERIFY(orko.connected());
        orko.sync->share("public again");
        QTRY_COMPARE(wiz.received().last(), QStringLiteral("public again"));
        QCOMPARE(secrets.count(), 1);
    }

    void aSleepingDeviceDoesNotGetAPrivateCopyLater() {
        Computer orko("Orko"), wiz("Wiz");
        Network network(wiz.sync->port());
        FoundDevice found = wiz.asFound();
        found.port = network.serverPort();
        orko.sync->deviceFound(found);
        orko.sync->add(wiz.sync->id());
        QTRY_COMPARE(wiz.sync->requestName(), QStringLiteral("Orko"));
        wiz.sync->acceptRequest();
        QTRY_VERIFY(orko.sync->confirming());
        orko.sync->confirmAdding();
        QTRY_VERIFY(orko.connected() && wiz.connected());
        QSignalSpy secrets(wiz.sync.get(), &DeviceSync::privateCopyReceived);
        orko.sync->sharePrivate("hunter2");
        QTRY_COMPARE(secrets.count(), 1);

        network.setWorking(false);
        orko.sync->sharePrivate("hunter3");
        QTest::qWait(3500);
        QVERIFY(orko.connected()); // It does not know better.
        network.setWorking(true);
        orko.sync->share("public");
        QTRY_COMPARE(wiz.received(), QStringList("public"));
        QTest::qWait(100);
        QCOMPARE(secrets.count(), 1);

        network.stopAfterAnswer(); // Falling asleep right after asking for it.
        orko.sync->sharePrivate("hunter3");
        QTest::qWait(3500);
        network.setWorking(true);
        orko.sync->share("public 2");
        QTRY_COMPARE(wiz.received(), QStringList({"public", "public 2"}));
        QTest::qWait(100);
        QCOMPARE(secrets.count(), 1);

        network.setWorking(false); // Only the newest password is sent, and none after a newer copy.
        orko.sync->sharePrivate("hunter3");
        orko.sync->sharePrivate("hunter4");
        network.setWorking(true);
        QTRY_COMPARE(secrets.count(), 2);
        QCOMPARE(secrets.at(1).at(0).toString(), QStringLiteral("hunter4"));
        network.setWorking(false);
        orko.sync->sharePrivate("hunter3");
        orko.sync->share("public 3");
        network.setWorking(true);
        QTRY_COMPARE(wiz.received(), QStringList({"public", "public 2", "public 3"}));
        QTest::qWait(200);
        QCOMPARE(secrets.count(), 2);

        network.setWorking(false); // Changing one's mind while the offer is out.
        orko.sync->sharePrivate("hunter4");
        QTest::qWait(50);
        orko.sync->setSharesPrivate(wiz.sync->id(), false);
        network.setWorking(true);
        QTest::qWait(200);
        QCOMPARE(secrets.count(), 2);
    }

    void aDeviceThatIsAwayNeverGetsAPrivateCopy() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        wiz.stop();
        QTRY_VERIFY(!orko.connected());
        orko.sync->sharePrivate("hunter2");
        orko.sync->share("public");
        wiz.start();
        QSignalSpy secrets(wiz.sync.get(), &DeviceSync::privateCopyReceived);
        orko.sync->deviceFound(wiz.asFound());
        QTRY_COMPARE(wiz.received(), QStringList("public"));
        QCOMPARE(secrets.count(), 0);
    }

    // With a number from before our commitment, someone in between could make
    // both screens show the same code.
    void aNumberSentTooEarlyIsRefused_data() {
        QTest::addColumn<bool>("helloAfterwards");
        QTest::newRow("no hello") << false;
        QTest::newRow("hello afterwards") << true;
    }
    void aNumberSentTooEarlyIsRefused() {
        QFETCH(bool, helloAfterwards);
        Computer orko("Orko");
        Attacker attacker;
        attacker.onSecured = [&](PeerConnection &connection) {
            connection.send({{"type", "number"}, {"value", QByteArray(PairingCode::NumberSize, 'x')}});
            if (helloAfterwards)
                connection.send(Attacker::hello());
        };
        orko.sync->deviceFound(attacker.asFound("Wiz"));
        orko.sync->add(attacker.identity.id());
        QTRY_VERIFY(orko.sync->askedId().isEmpty());
        QVERIFY(!attacker.messages.contains("reveal"));
        QCOMPARE(orko.sync->yours()->count(), 0);
    }

    void aFakeDeviceCannotAcceptItself() {
        Computer orko("Orko");
        Attacker attacker;
        attacker.onSecured = [](PeerConnection &connection) { connection.send(Attacker::hello()); };
        attacker.onMessage = [](PeerConnection &connection, const QCborMap &message) {
            if (message.value("type").toString() == "commit")
                connection.send({{"type", "number"}, {"value", QByteArray(PairingCode::NumberSize, 'x')}});
            else if (message.value("type").toString() == "reveal")
                connection.send({{"type", "accept"}});
        };
        orko.sync->deviceFound(attacker.asFound("Wiz"));
        orko.sync->add(attacker.identity.id());
        QTRY_VERIFY(orko.sync->confirming());
        orko.sync->share("private");
        QTest::qWait(200);
        QCOMPARE(orko.sync->yours()->count(), 0);
        QVERIFY(!attacker.messages.contains("copy"));
        orko.sync->cancelAdding();
        QCOMPARE(orko.sync->yours()->count(), 0);
    }

    void fakePacketsDoNotChangeWhatIsSaved() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        const auto saved = [&] {
            QFile file(orko.folder.filePath("devices.ini"));
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        const QByteArray before = saved();
        QVERIFY(before.contains(QByteArray::number(wiz.sync->port())));
        orko.sync->deviceFound({wiz.sync->id(), "Fake", QHostAddress("127.0.0.9"), 9});
        QCOMPARE(saved(), before);
        QVERIFY(orko.connected());
        orko.sync->deviceFound({QString(64, 'a'), "Far away", QHostAddress("203.0.113.5"), 9});
        QCOMPARE(orko.sync->nearby()->count(), 0);
    }

    void oneAddressCannotTakeEveryPlace() {
        Computer orko("Orko");
        std::vector<std::unique_ptr<QTcpSocket>> idle;
        for (int i = 0; i < 6; ++i) {
            idle.push_back(std::make_unique<QTcpSocket>());
            idle.back()->connectToHost(QHostAddress::LocalHost, orko.sync->port());
            QVERIFY(idle.back()->waitForConnected());
        }
        const auto open = [&] {
            return std::count_if(idle.begin(), idle.end(), [](const auto &socket) { return socket->state() == QAbstractSocket::ConnectedState; });
        };
        QTRY_COMPARE(open(), 3);
    }

    // One that asks and then says nothing. Without a limit it would keep others away.
    void aSilentStrangerDoesNotKeepOthersFromAsking() {
        Computer orko("Orko");
        QTemporaryDir folder;
        const auto identity = DeviceIdentity::loadOrCreate(folder.filePath("device.pem"));
        PeerConnection stranger(identity);
        QSignalSpy closed(&stranger, &PeerConnection::closed), received(&stranger, &PeerConnection::received);
        connect(&stranger, &PeerConnection::secured, this, [&] {
            stranger.send(Attacker::hello());
            stranger.send({{"type", "commit"}, {"value", QByteArray(PairingCode::NumberSize, 'x')}});
        });
        stranger.connectTo(QHostAddress::LocalHost, orko.sync->port());
        QTRY_COMPARE(received.count(), 2); // Hello and a number.
        QCOMPARE(closed.count(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(closed.count(), 1, 8000);
        QVERIFY(orko.sync->requestName().isEmpty());
    }

    void aFakePacketDoesNotKeepADeviceAway() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        wiz.stop();
        QTRY_VERIFY(!orko.connected());
        wiz.start();
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        FoundDevice fake = wiz.asFound();
        fake.port = silent.serverPort();
        orko.sync->deviceFound(fake);
        QTRY_VERIFY(silent.hasPendingConnections());
        const auto callAndLook = [&] {
            orko.sync->deviceFound(wiz.asFound());
            return orko.connected();
        };
        QTRY_VERIFY_WITH_TIMEOUT(callAndLook(), 5000);
    }

    void strangersHearTheNameOnlyWhenItMayBeFound() {
        Computer orko("Orko", DeviceKind::Laptop), wiz("Wiz");
        pair(orko, wiz); // Keeps it on the network.
        const auto helloToStranger = [&] {
            QTemporaryDir folder;
            const auto identity = DeviceIdentity::loadOrCreate(folder.filePath("device.pem"));
            PeerConnection stranger(identity);
            QSignalSpy received(&stranger, &PeerConnection::received);
            stranger.connectTo(QHostAddress::LocalHost, orko.sync->port());
            return received.wait() ? received.at(0).at(0).value<QCborMap>() : QCborMap();
        };
        QCOMPARE(helloToStranger().value("name").toString(), QStringLiteral("Orko"));
        orko.sync->setDiscoverable(false);
        const QCborMap hello = helloToStranger();
        QCOMPARE(hello.value("type").toString(), QStringLiteral("hello"));
        QVERIFY(!hello.contains(QStringLiteral("name")) && !hello.contains(QStringLiteral("kind")));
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

    // Not confirmed yet, so it would go again once the connection is back.
    void aCopyOnItsWayIsNotSentAgainOnceSyncIsOff() {
        Computer orko("Orko");
        Attacker device; // Never confirms a copy.
        PeerConnection *connected = nullptr;
        bool known = false;
        device.onSecured = [&](PeerConnection &connection) {
            connected = &connection;
            QCborMap hello = Attacker::hello();
            hello.insert(QStringLiteral("known"), known);
            connection.send(hello);
        };
        device.onMessage = [](PeerConnection &connection, const QCborMap &message) {
            const QString type = message.value("type").toString();
            if (type == "commit")
                connection.send({{"type", "number"}, {"value", QByteArray(PairingCode::NumberSize, 'x')}});
            else if (type == "reveal")
                connection.send({{"type", "accept"}});
            else if (type == "sync")
                connection.send({{"type", "sync"}, {"value", true}});
        };
        orko.sync->deviceFound(device.asFound("Wiz"));
        orko.sync->add(device.identity.id());
        QTRY_VERIFY(orko.sync->confirming());
        orko.sync->confirmAdding();
        QTRY_VERIFY(orko.connected());
        known = true;
        orko.sync->share("one");
        QTRY_COMPARE(device.messages.count("copy"), 1);
        orko.sync->setSync(device.identity.id(), false);
        QTRY_COMPARE(device.messages.count("sync"), 2);
        connected->abort();
        QTRY_COMPARE(device.messages.count("sync"), 3); // It is back.
        QTest::qWait(200);
        QCOMPARE(device.messages.count("copy"), 1);
    }

    void devicesAreRememberedAndMissedCopiesArriveLate() {
        Computer orko("Orko", DeviceKind::Laptop), wiz("Wiz", DeviceKind::Desktop);
        pair(orko, wiz);
        QCOMPARE(orko.yours(DeviceList::KindRole).toInt(), int(DeviceKind::Desktop));
        QCOMPARE(wiz.yours(DeviceList::KindRole).toInt(), int(DeviceKind::Laptop));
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
        QCOMPARE(wiz.yours(DeviceList::KindRole).toInt(), int(DeviceKind::Laptop)); // Also before it is connected.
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

    // Closing with something still unread drops the connection at once, and the
    // message about the removal with it.
    void removingWorksWhileCopiesArrive() {
        Computer orko("Orko"), wiz("Wiz");
        for (int round = 0; round < 5; ++round) {
            pair(orko, wiz);
            for (int i = 0; i < 20; ++i)
                wiz.sync->share(QString(100000, QChar('a' + i)));
            QTest::qWait(round * 3);
            orko.sync->remove(wiz.sync->id());
            QTRY_COMPARE(wiz.sync->yours()->count(), 0);
        }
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

        Computer hidden("Hidden"), other("Other");
        hidden.sync->setDiscoverable(false);
        pair(hidden, other);
        QVERIFY(hidden.sync->port() != 0);
    }
};

QTEST_GUILESS_MAIN(SyncTests)
#include "sync_tests.moc"
