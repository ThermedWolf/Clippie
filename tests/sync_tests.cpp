#include <QCborArray>
#include <QCborMap>
#include <QDirIterator>
#include <QFileInfo>
#include <QProcess>
#include <QSignalSpy>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUdpSocket>
#include <QtTest>
#include <memory>

#include "clip_image.h"
#include "clipboard_monitor.h"
#include "device_sync.h"
#include "pairing_code.h"
#include "peer_connection.h"
#include "pictures.h"

// Two or three Clippies in one process, talking over real encrypted
// connections on this computer. Only finding each other is done by hand.
// For a device that comes back at another port. Windows needs seconds to find out that
// nobody answers at the old one, and only then the new one is tried.
constexpr int ReturnMs = 10000;

class SyncTests : public QObject {
    Q_OBJECT

private:
    struct Computer {
        QTemporaryDir folder;
        QString name;
        DeviceKind::Kind kind;
        std::unique_ptr<DeviceSync> sync;
        std::unique_ptr<QSignalSpy> copies, images, files, filesNotSent, shown;

        explicit Computer(const QString &computerName, DeviceKind::Kind computerKind = DeviceKind::Unknown)
            : name(computerName), kind(computerKind) { start(); }
        void start() {
            sync = std::make_unique<DeviceSync>(DeviceSync::Options{folder.path(), name, 0, false, kind});
            sync->setDiscoverable(true);
            copies = std::make_unique<QSignalSpy>(sync.get(), &DeviceSync::copyReceived);
            images = std::make_unique<QSignalSpy>(sync.get(), &DeviceSync::imageReceived);
            files = std::make_unique<QSignalSpy>(sync.get(), &DeviceSync::filesReceived);
            filesNotSent = std::make_unique<QSignalSpy>(sync.get(), &DeviceSync::filesNotSent);
            shown = std::make_unique<QSignalSpy>(sync.get(), &DeviceSync::largeCopyArrived);
        }
        void stop() {
            for (auto *spy : {&copies, &images, &files, &filesNotSent, &shown})
                spy->reset();
            sync.reset();
        }
        // Everything from other devices that is on the disk.
        QStringList saved() const {
            QStringList paths;
            for (QDirIterator found(folder.filePath("received"), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); found.hasNext();)
                paths << found.next();
            return paths;
        }
        FoundDevice asFound() const { return {sync->id(), name, QHostAddress::LocalHost, sync->port()}; }
        QVariant yours(int role) const {
            return sync->yours()->count() ? sync->yours()->data(sync->yours()->index(0), role) : QVariant();
        }
        bool friendConnected() const {
            const DeviceList &friends = *sync->friends();
            return friends.count() && friends.data(friends.index(0), DeviceList::StatusRole).toInt() == DeviceList::Connected;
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

    static void befriend(Computer &a, Computer &b) {
        a.sync->deviceFound(b.asFound());
        a.sync->addFriend(b.sync->id());
        QTRY_COMPARE(b.sync->requestName(), a.name);
        QVERIFY(b.sync->pairingFriend());
        b.sync->acceptRequest();
        QTRY_VERIFY(a.sync->confirming());
        QVERIFY(a.sync->pairingFriend());
        a.sync->confirmAdding();
        QTRY_VERIFY(a.friendConnected() && b.friendConnected());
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

    // One of the user's devices that does what it wants.
    class OddDevice : public Attacker {
    public:
        PeerConnection *connection = nullptr;
        QList<QCborMap> received;
        QStringList takes{"image", "files"};

        OddDevice() {
            onSecured = [this](PeerConnection &secured) {
                connection = &secured;
                secured.setTrusted(); // It may get large messages.
                QCborMap hello = Attacker::hello();
                hello.insert(QStringLiteral("known"), m_known);
                secured.send(hello);
            };
            onMessage = [this](PeerConnection &from, const QCborMap &message) {
                received << message;
                const QString type = message.value("type").toString();
                if (type == "commit")
                    from.send({{"type", "number"}, {"value", QByteArray(PairingCode::NumberSize, 'x')}});
                else if (type == "reveal")
                    from.send({{"type", "accept"}});
                else if (type == "sync") {
                    if (!takes.isEmpty())
                        from.send({{"type", "takes"}, {"value", takes.join(u' ')}});
                    from.send({{"type", "sync"}, {"value", true}});
                }
            };
        }
        void joinTo(Computer &computer) {
            computer.sync->deviceFound(asFound("Wiz"));
            computer.sync->add(identity.id());
            QTRY_VERIFY(computer.sync->confirming());
            computer.sync->confirmAdding();
            QTRY_VERIFY(computer.connected());
            m_known = true;
        }
        QCborMap last(const QString &type) const {
            for (auto it = received.crbegin(); it != received.crend(); ++it)
                if (it->value("type").toString() == type)
                    return *it;
            return {};
        }
        void announceFiles(int sequence, const QList<std::pair<QString, qint64>> &files, qint64 size) {
            QCborArray list;
            for (const auto &[name, bytes] : files)
                list << QCborMap{{"name", name}, {"size", bytes}};
            connection->send({{"type", "large"}, {"sequence", sequence}, {"kind", "files"}, {"size", size}, {"files", list}});
        }
        void sendPart(int sequence, const QByteArray &data) {
            connection->send({{"type", "part"}, {"sequence", sequence}, {"value", data}});
        }

    private:
        bool m_known = false;
    };

    static QString makeFile(const QTemporaryDir &folder, const QString &name, const QByteArray &data) {
        QFile file(folder.filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() ? file.fileName() : QString();
    }
    static QByteArray contentOf(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("unreadable");
    }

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

    void aFakeDeviceCannotAcceptItself_data() {
        QTest::addColumn<QString>("question");
        QTest::newRow("as one of the user's own") << "commit";
        QTest::newRow("as a friend's") << "befriend";
    }
    void aFakeDeviceCannotAcceptItself() {
        QFETCH(QString, question);
        Computer orko("Orko");
        Attacker attacker;
        attacker.onSecured = [](PeerConnection &connection) {
            QCborMap hello = Attacker::hello();
            hello.insert(QStringLiteral("friends"), true);
            connection.send(hello);
        };
        attacker.onMessage = [question](PeerConnection &connection, const QCborMap &message) {
            if (message.value("type").toString() == question)
                connection.send({{"type", "number"}, {"value", QByteArray(PairingCode::NumberSize, 'x')}});
            else if (message.value("type").toString() == "reveal")
                connection.send({{"type", "accept"}});
        };
        orko.sync->deviceFound(attacker.asFound("Wiz"));
        if (question == "befriend")
            orko.sync->addFriend(attacker.identity.id());
        else
            orko.sync->add(attacker.identity.id());
        QTRY_VERIFY(orko.sync->confirming());
        orko.sync->share("private");
        orko.sync->sendTo(attacker.identity.id(), "private");
        QTest::qWait(200);
        QCOMPARE(orko.sync->yours()->count() + orko.sync->friends()->count(), 0);
        QVERIFY(!attacker.messages.contains("copy"));
        orko.sync->cancelAdding();
        QCOMPARE(orko.sync->yours()->count() + orko.sync->friends()->count(), 0);
    }

    // It would make this one of its own devices, and send it everything.
    void anOlderClippieIsNotAskedToBeAFriend() {
        Computer orko("Orko");
        Attacker older;
        older.onSecured = [](PeerConnection &connection) { connection.send(Attacker::hello()); };
        orko.sync->deviceFound(older.asFound("Wiz"));
        orko.sync->addFriend(older.identity.id());
        QTRY_VERIFY(orko.sync->problem().contains("Wiz has an older Clippie"));
        QVERIFY(orko.sync->askedId().isEmpty());
        QTest::qWait(100);
        QCOMPARE(older.messages, QStringList("hello"));
    }

    void aFriendGetsOnlyWhatIsSentToIt() {
        Computer orko("Orko"), wiz("Wiz"), anna("Anna");
        pair(orko, wiz);
        befriend(orko, anna);
        QCOMPARE(orko.sync->yours()->count() + anna.sync->friends()->count(), 2);
        QCOMPARE(anna.sync->yours()->count(), 0);
        QSignalSpy secrets(anna.sync.get(), &DeviceSync::privateCopyReceived), own(wiz.sync.get(), &DeviceSync::privateCopyReceived);
        QSignalSpy missed(orko.sync.get(), &DeviceSync::friendMissedCopy);
        QTemporaryDir folder;
        const ClipFiles files = *ClipFiles::fromPaths({makeFile(folder, "a.txt", "a")});
        const QByteArray first = Pictures::plain(5, 5), second = Pictures::plain(6, 6);
        const QString id = anna.sync->id();

        orko.sync->share("for my own devices");
        orko.sync->shareImage(first);
        orko.sync->shareFiles(files);
        orko.sync->sharePrivate("hunter2");
        anna.sync->share("not from Anna either");
        QTRY_VERIFY(wiz.copies->count() == 1 && wiz.images->count() == 1 && wiz.files->count() == 1 && own.count() == 1);
        orko.sync->sendTo(id, "for Anna");
        QTRY_COMPARE(anna.received(), QStringList("for Anna"));
        QCOMPARE(anna.copies->at(0).at(1).toBool(), false);
        QCOMPARE(anna.copies->at(0).at(5).toString(), QStringLiteral("Orko")); // Who sent it.
        QCOMPARE(wiz.copies->at(0).at(5).toString(), QString());
        orko.sync->sendImageTo(id, second);
        QTRY_COMPARE(anna.images->count(), 1);
        QCOMPARE(anna.images->at(0).at(0).value<ClipImage>().png, second);
        QVERIFY(anna.images->at(0).at(2).toBool() && !wiz.images->at(0).at(2).toBool()); // From a friend.
        QCOMPARE(anna.shown->at(0).at(3).toString(), QStringLiteral("Orko"));
        orko.sync->sendFilesTo(id, files);
        QTRY_COMPARE(anna.files->count(), 1);
        orko.sync->sendPrivateTo(id, "hunter3");
        QTRY_COMPARE(secrets.count(), 1);
        QCOMPARE(secrets.at(0).at(0).toString(), QStringLiteral("hunter3"));
        QCOMPARE(secrets.at(0).at(4).toString(), QStringLiteral("Orko"));

        // The user's own device is none of a friend's.
        orko.sync->sendTo(wiz.sync->id(), "a mistake");
        QTest::qWait(3200); // Longer than a private copy is on offer.
        QCOMPARE(wiz.copies->count() + wiz.images->count() + wiz.files->count() + own.count(), 4);
        QCOMPARE(orko.copies->count() + missed.count(), 0);
    }

    void aFriendIsRememberedAndWhatWasSentWaits() {
        Computer orko("Orko"), anna("Anna");
        befriend(orko, anna);
        QFile file(orko.folder.filePath("devices.ini"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray saved = file.readAll();
        // An older Clippie takes a group with only an id for one of the user's own devices.
        QVERIFY(saved.contains("[friend-" + anna.sync->id().toLatin1()) && !saved.contains("[" + anna.sync->id().toLatin1()));
        orko.stop();
        orko.start();
        QCOMPARE(orko.sync->friends()->count(), 1);
        QCOMPARE(orko.sync->yours()->count(), 0);

        anna.stop();
        const QString id = orko.sync->friends()->data(orko.sync->friends()->index(0), DeviceList::DeviceIdRole).toString();
        QSignalSpy missed(orko.sync.get(), &DeviceSync::friendMissedCopy);
        QTemporaryDir folder;
        orko.sync->sendPrivateTo(id, "hunter2");
        orko.sync->sendFilesTo(id, *ClipFiles::fromPaths({makeFile(folder, "a.txt", "a")}));
        QCOMPARE(missed.count(), 2); // These do not wait.
        orko.sync->sendTo(id, "for later");
        orko.sync->sendImageTo(id, Pictures::plain(5, 5));
        orko.sync->share("not for Anna");
        orko.sync->forgetFiles(); // As when the user does not share files with own devices.
        anna.start();
        QSignalSpy secrets(anna.sync.get(), &DeviceSync::privateCopyReceived);
        orko.sync->deviceFound(anna.asFound());
        QTRY_VERIFY_WITH_TIMEOUT(anna.copies->count() == 1 && anna.images->count() == 1, ReturnMs);
        QCOMPARE(anna.received(), QStringList("for later"));
        QVERIFY(anna.copies->at(0).at(1).toBool() && anna.images->at(0).at(1).toBool());
        QCOMPARE(anna.shown->count(), 1); // Nobody would notice it otherwise.
        QCOMPARE(anna.files->count() + secrets.count(), 0);

        anna.sync->remove(orko.sync->id());
        QTRY_COMPARE(orko.sync->friends()->count(), 0);
    }

    // What the user copies next is nothing the friend's device gets.
    void aNewerCopyHereDoesNotHoldUpWhatAFriendGets() {
        Computer orko("Orko"), anna("Anna");
        befriend(orko, anna);
        const QByteArray large = Pictures::noise(900, 900, 5);
        QVERIFY(large.size() > 2 * LargeCopySender::PartBytes);
        orko.sync->sendImageTo(anna.sync->id(), large);
        orko.sync->sendImageTo(anna.sync->id(), Pictures::plain(5, 5));
        orko.sync->share("copied here");
        orko.sync->forgetPrivateCopy();
        QTRY_COMPARE(anna.images->count(), 2);
        QVERIFY(!anna.images->at(0).at(1).toBool() && !anna.images->at(1).at(1).toBool());
        orko.sync->sendPrivateTo(anna.sync->id(), "hunter2");
        QSignalSpy secrets(anna.sync.get(), &DeviceSync::privateCopyReceived);
        orko.sync->share("copied here too");
        QTRY_COMPARE(secrets.count(), 1);
        QCOMPARE(anna.copies->count(), 0);
    }

    void privateCopiesForSeveralDevicesDoNotReplaceEachOther() {
        Computer orko("Orko"), wiz("Wiz"), anna("Anna"), bob("Bob");
        pair(orko, wiz);
        befriend(orko, anna);
        befriend(orko, bob);
        QSignalSpy own(wiz.sync.get(), &DeviceSync::privateCopyReceived), first(anna.sync.get(), &DeviceSync::privateCopyReceived);
        QSignalSpy second(bob.sync.get(), &DeviceSync::privateCopyReceived), missed(orko.sync.get(), &DeviceSync::friendMissedCopy);
        orko.sync->sendPrivateTo(anna.sync->id(), "for Anna");
        orko.sync->sendPrivateTo(bob.sync->id(), "for Bob");
        orko.sync->sharePrivate("for my own");
        QTRY_VERIFY(own.count() == 1 && first.count() == 1 && second.count() == 1);
        QCOMPARE(own.at(0).at(0).toString(), QStringLiteral("for my own"));
        QCOMPARE(first.at(0).at(0).toString(), QStringLiteral("for Anna"));
        QCOMPARE(second.at(0).at(0).toString(), QStringLiteral("for Bob"));
        QTest::qWait(3200); // Longer than they are on offer.
        QCOMPARE(own.count() + first.count() + second.count(), 3);
        QCOMPARE(missed.count(), 0);
    }

    void tellsThatAFriendDidNotTakeAnImage() {
        Computer orko("Orko"), wiz("Wiz"), anna("Anna");
        pair(orko, wiz);
        befriend(orko, anna);
        QSignalSpy missed(orko.sync.get(), &DeviceSync::friendMissedCopy);
        anna.sync->setTakesCopies(false); // As while Clippie is paused there.
        wiz.sync->setTakesCopies(false);
        orko.sync->shareImage(Pictures::plain(5, 5));
        orko.sync->sendImageTo(anna.sync->id(), Pictures::plain(6, 6));
        QTRY_COMPARE(missed.count(), 1);
        QTest::qWait(200);
        QCOMPARE(missed.count() + anna.images->count() + wiz.images->count(), 1);
        QCOMPARE(orko.filesNotSent->count(), 0); // The user did not send that one on purpose.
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
        QTRY_VERIFY_WITH_TIMEOUT(orko.connected() && wiz.connected(), ReturnMs);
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
        QTRY_VERIFY_WITH_TIMEOUT(orko.connected(), ReturnMs);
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

    void imagesArriveWithTextInBetween() {
        Computer orko("Orko", DeviceKind::Laptop), wiz("Wiz");
        pair(orko, wiz);
        const QByteArray large = Pictures::noise(1200, 1000, 1); // More than six parts.
        QVERIFY(large.size() > 6 * LargeCopySender::PartBytes);
        QStringList order;
        connect(wiz.sync.get(), &DeviceSync::copyReceived, this, [&] { order << "text"; });
        connect(wiz.sync.get(), &DeviceSync::imageReceived, this, [&] { order << "image"; });
        orko.sync->shareImage(large);
        orko.sync->share("in between");
        QTRY_COMPARE(wiz.images->count(), 1);
        QCOMPARE(order, QStringList({"text", "image"}));
        QCOMPARE(wiz.images->at(0).at(0).value<ClipImage>().png, large);
        QVERIFY(wiz.images->at(0).at(1).toBool()); // The text is newer, so it stays on the clipboard.
        QCOMPARE(wiz.shown->count(), 0);

        const QByteArray small = Pictures::plain(20, 10);
        orko.sync->shareImage(small);
        QTRY_COMPARE(wiz.images->count(), 2);
        QCOMPARE(wiz.images->at(1).at(0).value<ClipImage>().png, small);
        QVERIFY(!wiz.images->at(1).at(1).toBool());
        QTRY_COMPARE(wiz.shown->count(), 1);
        QCOMPARE(wiz.shown->at(0).at(0).value<DeviceKind::Kind>(), DeviceKind::Laptop);
        QVERIFY(orko.connected() && orko.images->isEmpty());
    }

    // The image still waits its turn when the text goes out, and is announced after it.
    void aWaitingImageDoesNotReplaceANewerCopy() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        const auto sendTwo = [&](quint32 seed) {
            orko.sync->shareImage(Pictures::noise(1200, 1000, seed));
            orko.sync->shareImage(Pictures::noise(9, 9, seed));
        };
        sendTwo(1);
        orko.sync->share("newer");
        QTRY_COMPARE(wiz.images->count(), 2);
        QVERIFY(wiz.images->at(0).at(1).toBool() && wiz.images->at(1).at(1).toBool());
        QCOMPARE(wiz.shown->count(), 0);

        orko.sync->setSharesPrivate(wiz.sync->id(), true);
        sendTwo(2);
        orko.sync->sharePrivate("a password");
        QTRY_COMPARE(wiz.images->count(), 4);
        QVERIFY(wiz.images->at(3).at(1).toBool());

        // Also when the newer one comes from the other side.
        sendTwo(3);
        wiz.sync->share("from there");
        QTRY_COMPARE(orko.copies->count(), 1);
        QTRY_COMPARE(wiz.images->count(), 6);
        QVERIFY(wiz.images->at(5).at(1).toBool());
    }

    void aCompleteImageSurvivesALostConnection() {
        Computer orko("Orko");
        OddDevice device;
        device.joinTo(orko);
        const QByteArray image = Pictures::noise(2000, 1500, 5); // Takes a while to check.
        device.connection->send({{"type", "large"}, {"sequence", 1}, {"kind", "image"}, {"size", image.size()}});
        QTRY_COMPARE(device.messages.count("next"), 1);
        // Closes as soon as everything is there, before the check can be ready.
        connect(device.connection, &PeerConnection::received, device.connection, [&](const QCborMap &message) {
            if (message.value("type").toString() == "confirm")
                device.connection->abort();
        });
        for (qsizetype sent = 0; sent < image.size(); sent += LargeCopySender::PartBytes)
            device.sendPart(1, image.mid(sent, LargeCopySender::PartBytes));
        QTRY_VERIFY(!orko.connected());
        QTRY_COMPARE(orko.images->count(), 1);
        QCOMPARE(orko.images->at(0).at(0).value<ClipImage>().png, image);
    }

    void imagesKeepTheirOrder() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        const QByteArray large = Pictures::noise(1500, 1000, 4), small = Pictures::plain(3, 3);
        orko.sync->shareImage(large);
        orko.sync->shareImage(small);
        QTRY_COMPARE(wiz.images->count(), 2);
        QCOMPARE(wiz.images->at(0).at(0).value<ClipImage>().png, large);
        QCOMPARE(wiz.images->at(1).at(0).value<ClipImage>().png, small);
        QVERIFY(!wiz.images->at(1).at(1).toBool());
    }

    void whatIsCopiedHereIsNotReplacedByAnImageOnItsWay() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        orko.sync->shareImage(Pictures::noise(1000, 1000, 2));
        connect(wiz.sync.get(), &DeviceSync::copyReceived, this, [] { QFAIL("no text was sent"); });
        QTest::qWait(1);
        QVERIFY(wiz.images->isEmpty());
        wiz.sync->copiedHere();
        // It may only start arriving after that, and then it is the newest after all.
        QTRY_COMPARE(wiz.images->count(), 1);

        OddDevice device;
        device.joinTo(orko);
        const QByteArray image = Pictures::plain(9, 9);
        device.connection->send({{"type", "large"}, {"sequence", 1}, {"kind", "image"}, {"size", image.size()}});
        QTRY_COMPARE(device.messages.count("next"), 1);
        orko.sync->copiedHere();
        device.sendPart(1, image);
        QTRY_COMPARE(orko.images->count(), 1);
        QVERIFY(orko.images->at(0).at(1).toBool());
    }

    void imagesWaitForADeviceThatIsAwayAndFilesDoNot() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        QTemporaryDir folder;
        wiz.stop();
        QTRY_VERIFY(!orko.connected());
        const QByteArray first = Pictures::plain(5, 5), second = Pictures::plain(6, 6);
        orko.sync->shareImage(first);
        orko.sync->shareImage(second);
        orko.sync->shareImage(first); // The same one again goes once.
        orko.sync->shareFiles(*ClipFiles::fromPaths({makeFile(folder, "a.txt", "a")}));
        wiz.start();
        orko.sync->deviceFound(wiz.asFound());
        QTRY_COMPARE_WITH_TIMEOUT(wiz.images->count(), 2, ReturnMs);
        QCOMPARE(wiz.images->at(0).at(0).value<ClipImage>().png, second);
        QCOMPARE(wiz.images->at(1).at(0).value<ClipImage>().png, first);
        QVERIFY(wiz.images->at(1).at(1).toBool());
        QTest::qWait(100);
        QCOMPARE(wiz.files->count() + wiz.shown->count() + orko.filesNotSent->count(), 0);

        wiz.stop();
        QTRY_VERIFY(!orko.connected());
        orko.sync->shareImage(first);
        orko.sync->forgetWaitingCopies(); // The history was cleared.
        wiz.start();
        orko.sync->deviceFound(wiz.asFound());
        QTRY_VERIFY(orko.connected() && wiz.connected());
        QTest::qWait(200);
        QCOMPARE(wiz.images->count(), 0);
    }

    void filesArriveInAPrivateFolder() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        QTemporaryDir folder, other;
        QByteArray large(3 * LargeCopySender::PartBytes + 17, 0);
        QRandomGenerator(3).fillRange(reinterpret_cast<quint32 *>(large.data()), large.size() / 4);
        QFile program(makeFile(folder, "run.sh", "#!/bin/sh"));
        QVERIFY(program.setPermissions(program.permissions() | QFile::ExeOwner));
        const ClipFiles files = *ClipFiles::fromPaths({makeFile(folder, "empty", ""), makeFile(folder, "large \u00E9.bin", large), program.fileName(),
                                                       makeFile(other, "Run.sh", "other"), makeFile(other, "nothing", "")});
        orko.sync->shareFiles(files);
        QTRY_COMPARE(wiz.files->count(), 1);
        const ClipFiles arrived = wiz.files->at(0).at(0).value<ClipFiles>();
        QVERIFY(!wiz.files->at(0).at(1).toBool());
        QCOMPARE(wiz.shown->count(), 1);
        QCOMPARE(arrived.names(), QStringLiteral("empty\nlarge \u00E9.bin\nrun.sh\nRun (2).sh\nnothing"));
        QCOMPARE(arrived.size, large.size() + 9 + 5);
        const QList<QByteArray> contents{"", large, "#!/bin/sh", "other", ""};
        for (int i = 0; i < contents.size(); ++i) {
            QCOMPARE(contentOf(arrived.paths.at(i)), contents.at(i));
#ifndef Q_OS_WIN
            constexpr auto others = QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther;
            const QFileInfo file(arrived.paths.at(i));
            QVERIFY(!(file.permissions() & (others | QFile::ExeOwner)));
            QVERIFY(!(QFileInfo(file.path()).permissions() & (others | QFile::ExeOther)));
#endif
        }
#ifdef Q_OS_WIN
        QVERIFY(contentOf(arrived.paths.at(2) + ":Zone.Identifier").contains("ZoneId=3"));
#endif
        orko.sync->shareFiles(*ClipFiles::fromPaths({files.paths.at(0)})); // Nothing but an empty file.
        QTRY_COMPARE(wiz.files->count(), 2);
        QCOMPARE(orko.filesNotSent->count(), 0);

        wiz.sync->removeReceivedFiles(QDateTime::currentDateTime()); // The history was cleared.
        QCOMPARE(wiz.saved(), QStringList());
    }

    void someFilesAreNeverSent() {
        Computer orko("Orko"), wiz("Wiz");
        pair(orko, wiz);
        QTemporaryDir folder;
        const QString small = makeFile(folder, "small", "small");
        QFile large(folder.filePath("large"));
        QVERIFY(large.open(QIODevice::WriteOnly) && large.resize(FilesReader::MaxBytes));
        large.close();
        QList<QStringList> refused{{small, folder.path()}, {small, large.fileName()}, QStringList(FilesReader::MostFiles + 1, small)};
#ifndef Q_OS_WIN
        QVERIFY(QProcess::execute("mkfifo", {folder.filePath("pipe")}) == 0);
        refused << QStringList{folder.filePath("pipe")} << QStringList{"/dev/zero"};
#endif
        for (const QStringList &paths : std::as_const(refused)) {
            orko.filesNotSent->clear();
            orko.sync->shareFiles(*ClipFiles::fromPaths(paths));
            QTRY_COMPARE(orko.filesNotSent->count(), 1);
            QCOMPARE(orko.filesNotSent->at(0).at(0).value<LargeCopySender::Problem>(), LargeCopySender::NotAllowed);
        }
        orko.filesNotSent->clear();
        orko.sync->shareFiles(*ClipFiles::fromPaths({folder.filePath("gone")}));
        QTRY_COMPARE(orko.filesNotSent->count(), 1);
        QCOMPARE(orko.filesNotSent->at(0).at(0).value<LargeCopySender::Problem>(), LargeCopySender::NotArrived);
        QCOMPARE(wiz.files->count(), 0);
        QCOMPARE(wiz.saved(), QStringList());
        orko.sync->shareFiles(*ClipFiles::fromPaths({small})); // And none of that keeps the next from going.
        QTRY_COMPARE(wiz.files->count(), 1);
    }

    void aFileThatChangesOnItsWayIsStopped() {
        Computer orko("Orko");
        OddDevice device;
        device.joinTo(orko);
        QTemporaryDir folder;
        const QString path = makeFile(folder, "report", QByteArray(LargeCopySender::PartBytes + 5, 'a'));
        const QString second = makeFile(folder, "second", "12345");
        orko.sync->shareFiles(*ClipFiles::fromPaths({path, second}));
        QTRY_COMPARE(device.messages.count("large"), 1);
        const QCborValue sequence = device.last("large").value("sequence");
        device.connection->send({{"type", "next"}, {"sequence", sequence}});
        QTRY_COMPARE(device.messages.count("part"), 1);
        makeFile(folder, "second", "something else"); // Not what was announced.
        device.connection->send({{"type", "next"}, {"sequence", sequence}});
        QTRY_COMPARE(device.messages.count("stop"), 1);
        QCOMPARE(device.messages.count("part"), 1);
        QTRY_COMPARE(orko.filesNotSent->count(), 1);
    }

    void turningFilesOffStopsThem() {
        Computer orko("Orko");
        OddDevice device;
        device.joinTo(orko);
        QTemporaryDir folder;
        orko.sync->shareFiles(*ClipFiles::fromPaths({makeFile(folder, "a", QByteArray(2 * LargeCopySender::PartBytes, 'a'))}));
        QTRY_COMPARE(device.messages.count("large"), 1);
        device.connection->send({{"type", "next"}, {"sequence", device.last("large").value("sequence")}});
        QTRY_COMPARE(device.messages.count("part"), 1);
        orko.sync->forgetFiles();
        QTRY_COMPARE(device.messages.count("stop"), 1);
        device.connection->send({{"type", "next"}, {"sequence", device.last("large").value("sequence")}});
        orko.sync->shareImage(Pictures::plain(4, 4)); // Images go on.
        QTRY_COMPARE(device.messages.count("large"), 2);
        QCOMPARE(device.messages.count("part"), 1);
        QCOMPARE(orko.filesNotSent->count(), 0); // The user knows.
    }

    // Now an older version, but a newer one was there before.
    void anOlderClippieGetsNoImagesOrFiles() {
        Computer orko("Orko");
        OddDevice device;
        QTemporaryDir folder;
        device.joinTo(orko);
        device.takes.clear();
        device.connection->abort();
        QTRY_VERIFY(!orko.connected());
        orko.sync->shareImage(Pictures::plain(4, 4));
        QTRY_VERIFY(orko.connected());
        orko.sync->shareImage(Pictures::plain(5, 5));
        orko.sync->shareFiles(*ClipFiles::fromPaths({makeFile(folder, "a", "a")}));
        orko.sync->share("text");
        QTRY_COMPARE(device.messages.count("copy"), 1);
        QTest::qWait(100);
        QCOMPARE(device.messages.count("large"), 0);
        // The first Android apps know nothing else, and end the connection over it.
        for (const QCborMap &message : std::as_const(device.received))
            for (const auto &[key, value] : message)
                QVERIFY2(value.isString() || value.isByteArray() || value.isInteger() || value.isBool(), qPrintable(key.toString()));
    }

    void aLostConnectionLeavesNothingBehind() {
        Computer orko("Orko");
        OddDevice device;
        device.joinTo(orko);
        QTemporaryDir folder;
        // Files to Orko, that stop halfway.
        device.announceFiles(1, {{"half", 100}}, 100);
        QTRY_COMPARE(device.messages.count("next"), 1);
        device.sendPart(1, QByteArray(50, 'x'));
        QTRY_COMPARE(device.messages.count("next"), 2);
        QCOMPARE(orko.saved().size(), 1);
        // Files and an image from Orko, that stop as well.
        orko.sync->shareFiles(*ClipFiles::fromPaths({makeFile(folder, "a", "a")}));
        orko.sync->shareImage(Pictures::plain(4, 4));
        QTRY_COMPARE(device.messages.count("large"), 1);
        device.connection->abort();
        QTRY_COMPARE(orko.saved(), QStringList());
        QTRY_COMPARE(orko.filesNotSent->count(), 1);
        QTRY_COMPARE(device.messages.count("large"), 2); // Only the image comes again.
        QCOMPARE(device.last("large").value("kind").toString(), QStringLiteral("image"));
        QVERIFY(device.last("large").value("late").toBool());
        QCOMPARE(orko.files->count(), 0);
    }

    // It ends the connection each time, as one that crashes over it would.
    void anImageIsNotTriedForever() {
        Computer orko("Orko");
        OddDevice device;
        device.joinTo(orko);
        const auto answer = device.onMessage;
        device.onMessage = [answer](PeerConnection &from, const QCborMap &message) {
            answer(from, message);
            if (message.value("type").toString() == "large")
                from.abort();
        };
        orko.sync->shareImage(Pictures::plain(4, 4));
        const auto isOver = [&] {
            orko.sync->deviceFound(device.asFound("Wiz"));
            return device.messages.count("large") == 3 && orko.connected();
        };
        QTRY_VERIFY_WITH_TIMEOUT(isOver(), 10000);
        QTest::qWait(200);
        QCOMPARE(device.messages.count("large"), 3);
        QVERIFY(orko.connected());
    }

    void badAnnouncementsAreRefused() {
        Computer orko("Orko");
        OddDevice device;
        device.joinTo(orko);
        const QList<std::pair<QString, qint64>> many(FilesReader::MostFiles + 1, {"a", 0});
        const std::initializer_list<std::pair<QList<std::pair<QString, qint64>>, qint64>> bad{
            {{{"a", FilesReader::MaxBytes + 1}}, FilesReader::MaxBytes + 1},
            {{{"a", FilesReader::MaxBytes}, {"b", 1}}, FilesReader::MaxBytes + 1},
            {{{"a", 10}}, 5},
            {{{"a", 10}, {"b", -5}}, 5},
            {{{"a", std::numeric_limits<qint64>::max()}, {"b", std::numeric_limits<qint64>::max()}}, -2},
            {{{"a", -1}}, -1},
            {{}, 0},
            {many, 0},
        };
        int sequence = 0;
        for (const auto &[files, size] : bad)
            device.announceFiles(++sequence, files, size);
        for (const qint64 size : {qint64(ClipImage::MaxBytes + 1), qint64(0), qint64(-1)})
            device.connection->send({{"type", "large"}, {"sequence", ++sequence}, {"kind", "image"}, {"size", size}});
        device.connection->send({{"type", "large"}, {"sequence", ++sequence}, {"kind", "program"}, {"size", 5}});
        device.connection->send({{"type", "large"}});
        QTRY_COMPARE(device.messages.count("refuse"), sequence + 1);
        QCOMPARE(device.messages.count("next"), 0);
        QCOMPARE(orko.saved(), QStringList());

        orko.sync->setTakesCopies(false); // Paused.
        device.announceFiles(50, {{"a", 1}}, 1);
        QTRY_COMPARE(device.messages.count("refuse"), sequence + 2);
        orko.sync->setTakesCopies(true);
        orko.sync->setSync(device.identity.id(), false);
        device.announceFiles(51, {{"a", 1}}, 1);
        QTRY_COMPARE(device.messages.count("refuse"), sequence + 3);
        QVERIFY(QDir(orko.folder.filePath("received")).isEmpty());
    }

    void moreThanAnnouncedEndsTheConnection() {
        Computer orko("Orko");
        OddDevice device;
        device.joinTo(orko);
        device.sendPart(7, "never announced"); // Ignored: it could have been stopped here.
        device.announceFiles(1, {{"a", 10}}, 10);
        QTRY_COMPARE(device.messages.count("next"), 1);
        QVERIFY(orko.connected());
        device.sendPart(1, QByteArray(11, 'x'));
        QTRY_VERIFY(!orko.connected());
        QCOMPARE(orko.files->count(), 0);
        QVERIFY(QDir(orko.folder.filePath("received")).isEmpty());
    }

    void namesCannotLeaveTheFolder() {
        Computer orko("Orko");
        OddDevice device;
        device.joinTo(orko);
        const QStringList names{"../../evil", "/etc/passwd", "C:\\evil.exe", "..", "", "a\nb", "a\nb", "NUL.txt", "x:stream", QString(5000, 'n') + ".txt"};
        QList<std::pair<QString, qint64>> files;
        for (const QString &name : names)
            files << std::pair(name, 1);
        device.announceFiles(1, files, names.size());
        QTRY_COMPARE(device.messages.count("next"), 1);
        device.sendPart(1, QByteArray(names.size(), 'x'));
        QTRY_COMPARE(orko.files->count(), 1);
        const QStringList paths = orko.files->at(0).at(0).value<ClipFiles>().paths;
        const QString folder = QFileInfo(paths.at(0)).path();
        QCOMPARE(QFileInfo(folder).path(), orko.folder.filePath("received"));
        QCOMPARE(QDir(folder).entryList(QDir::Files | QDir::Hidden).size(), names.size());
        for (const QString &path : paths)
            QCOMPARE(QFileInfo(path).path(), folder);
    }

    void damagedImagesAreNotShown() {
        Computer orko("Orko");
        OddDevice device;
        device.joinTo(orko);
        QByteArray huge = Pictures::plain(4, 4);
        huge.replace(16, 8, QByteArray::fromHex("0000ea600000ea60")); // Says it is 60000 pixels wide and high.
        int sequence = 0;
        for (const QByteArray &data : {huge, QByteArray("<svg/>"), Pictures::fileOf(QImage(4, 4, QImage::Format_RGB32), "bmp"), Pictures::plain(3, 3)}) {
            device.connection->send({{"type", "large"}, {"sequence", ++sequence}, {"kind", "image"}, {"size", data.size()}});
            QTRY_COMPARE(device.messages.count("next"), sequence);
            device.sendPart(sequence, data);
            QTRY_COMPARE(device.messages.count("confirm"), sequence);
        }
        QTRY_COMPARE(orko.images->count(), 1);
        QCOMPARE(orko.images->at(0).at(0).value<ClipImage>().size, QSize(3, 3));
        QCOMPARE(orko.shown->count(), 1);
    }

    void onlyWhatIsAnnouncedCanBeAskedFor() {
        Computer orko("Orko");
        OddDevice device;
        device.joinTo(orko);
        for (int sequence = 0; sequence < 5; ++sequence)
            device.connection->send({{"type", "next"}, {"sequence", sequence}});
        const QByteArray image = Pictures::plain(4, 4);
        orko.sync->shareImage(image);
        QTRY_COMPARE(device.messages.count("large"), 1);
        const QCborMap next{{"type", "next"}, {"sequence", device.last("large").value("sequence")}};
        for (int i = 0; i < 5; ++i)
            device.connection->send(next);
        orko.sync->shareImage(Pictures::plain(5, 5)); // The next one is not held up by that.
        QTRY_COMPARE(device.messages.count("large"), 2);
        QCOMPARE(device.messages.count("part"), 1);
        QCOMPARE(device.last("part").value("value").toByteArray(), image);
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
