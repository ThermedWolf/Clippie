#include "device_sync.h"

#include <QCborMap>
#include <QDateTime>
#include <QNetworkInformation>
#include <QNetworkInterface>
#include <QSettings>
#include <algorithm>
#include <utility>

#include "bar_side.h"
#include "hex_color.h"
#include "clipboard_monitor.h"
#include "large_copy_receiver.h"
#include "message_names.h"
#include "pairing_code.h"
#include "peer_connection.h"
#include "private_file.h"

using namespace MessageNames;

namespace {

constexpr int ProtocolVersion = 1;
constexpr int SearchMs = 3500;
constexpr int PairingLimitMs = 90000;
// The first steps go by themselves. Whoever is silent there keeps others from asking.
constexpr int RevealLimitMs = 5000;
constexpr int StrangerLimitMs = 15000;
constexpr int GoodbyeLimitMs = 5000;
constexpr int MostStrangers = 8;
constexpr int MostFromOneAddress = 3;
constexpr int MostNearby = 50;
// After a request that came to nothing, strangers cannot ask again at once. This
// also keeps someone in between from trying until the codes happen to be equal.
constexpr int RefusalRestMs = 30000;
constexpr int ConfirmLimitMs = 10000;
constexpr int OfferLimitMs = 3000;
// After these it waits until the device calls out, or until there is a new copy.
constexpr int RetryDelaysMs[]{1000, 5000, 20000};
// Two connections made within this time are the two devices calling each other.
constexpr int SameMomentMs = 5000;
// On a local network, a device that is really there answers sooner.
constexpr int StuckMs = 1000;
// In front of the id of a friend's device in the saved file. An older Clippie skips those,
// where it would otherwise send them every copy.
constexpr QLatin1StringView FriendGroup("friend-");

// By the clock on the wall, because timers stand still while a computer sleeps.
bool isWithinOfferLimit(qint64 since) {
    const qint64 passed = QDateTime::currentMSecsSinceEpoch() - since;
    return passed >= 0 && passed <= OfferLimitMs;
}

bool isUsable(const QString &text) {
    return text.size() <= ClipboardMonitor::MaxTextLength && !text.trimmed().isEmpty();
}

bool isOnLocalNetwork(const QHostAddress &address) {
    const auto networks = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &network : networks) {
        const auto entries = network.addressEntries();
        for (const QNetworkAddressEntry &entry : entries)
            if (address.isInSubnet(entry.ip(), entry.prefixLength()))
                return true;
    }
    return false;
}

} // namespace

DeviceSync::DeviceSync(const Options &options, QObject *parent)
    : QObject(parent), m_options(options),
      m_identity(DeviceIdentity::loadOrCreate(options.folder + QStringLiteral("/device.pem"))), m_finder(options.port, options.kind),
      m_receivedFiles(options.folder + QStringLiteral("/received")) {
    m_options.name = DeviceFinder::cleanName(options.name);
    m_pairingLimit.setSingleShot(true);
    connect(&m_pairingLimit, &QTimer::timeout, this, [this] {
        const bool otherIsSilent = m_pairing.asking ? !m_pairing.agreedThere : m_pairing.agreedHere;
        endPairing(otherIsSilent ? QT_TR_NOOP("%1 did not answer.") : nullptr);
    });
    m_searching.setSingleShot(true);
    m_searching.setInterval(SearchMs);
    connect(&m_searching, &QTimer::timeout, this, [this] {
        emit searchingChanged();
        updateNetwork();
    });
    connect(&m_finder, &DeviceFinder::found, this, &DeviceSync::deviceFound);
    if (options.findDevices && QNetworkInformation::loadDefaultBackend()) {
        connect(QNetworkInformation::instance(), &QNetworkInformation::reachabilityChanged, this,
                [this](QNetworkInformation::Reachability reachability) {
                    if (reachability != QNetworkInformation::Reachability::Disconnected)
                        m_finder.callOut();
                });
    }
    loadDevices();
    if (!m_identity.isValid())
        setProblem(QT_TR_NOOP("Sharing between devices is not available: the key of this device could not be made."));
    updateNetwork();
}

DeviceSync::~DeviceSync() {
    const auto connections = findChildren<PeerConnection *>();
    for (PeerConnection *connection : connections) {
        connection->disconnect(this);
        connection->abort();
    }
}

QString DeviceSync::problem() const {
    const QString text = m_problem ? tr(m_problem) : QString();
    return m_problemName.isEmpty() ? text : text.arg(m_problemName);
}

QString DeviceSync::requestName() const {
    return m_pairing.asking || m_pairing.agreedHere || m_pairing.code.isEmpty() ? QString() : m_pairing.name;
}

QString DeviceSync::askedId() const {
    return m_pairing.asking ? m_pairing.id : QString();
}

void DeviceSync::setDiscoverable(bool discoverable) {
    if (m_discoverable == discoverable)
        return;
    m_discoverable = discoverable;
    updateNetwork();
}

void DeviceSync::setBarSide(Qt::Edge side) {
    if (m_barSide == side)
        return;
    m_barSide = side;
    m_finder.setBarSide(side);
    sendToConnected(messageOf(Bar, BarSide::nameOf(side)));
}

void DeviceSync::setAccent(const QString &color) {
    if (m_accent == color)
        return;
    m_accent = color;
    m_finder.setAccent(color);
    sendToConnected(messageOf(Color, color));
}

void DeviceSync::sendToConnected(const QCborMap &message) {
    for (const Device &device : std::as_const(m_devices))
        if (device.connection)
            device.connection->send(message);
}

void DeviceSync::updateNetwork() {
    m_finder.setName(m_discoverable ? m_options.name : QString());
    if (!m_identity.isValid() || (!m_discoverable && m_devices.isEmpty() && !searching())) {
        m_finder.stop();
        m_server.close();
        return;
    }
    if (m_server.isListening())
        return;
    // The fixed port is the one a firewall can be opened for. Another user on the
    // same computer may already have it.
    if (!m_server.listen(QHostAddress::AnyIPv4, m_options.port) && !m_server.listen(QHostAddress::AnyIPv4)) {
        setProblem(QT_TR_NOOP("Other devices cannot reach this one: the network is not available."));
        return;
    }
    if (m_options.findDevices && m_finder.start(m_identity.id(), m_server.serverPort()))
        m_finder.callOut();
}

void DeviceSync::search() {
    // The one being added stays, or it could no longer be confirmed.
    m_nearby.removeIf([this](const auto &device) { return device.key() != askedId(); });
    updateLists();
    m_searching.start();
    emit searchingChanged();
    updateNetwork();
    m_finder.callOut();
}

// Anyone on the network can send these, so nothing here is saved or trusted.
void DeviceSync::deviceFound(const FoundDevice &found) {
    if (!isOnLocalNetwork(found.address))
        return;
    const auto device = m_devices.find(found.id);
    if (device != m_devices.end()) {
        dropStuckAttempt(*device, found);
        device->address = found.address;
        device->port = found.port;
        device->retries = 0;
        connectDevice(found.id);
        return;
    }
    if (found.id == askedId())
        return;
    if (found.name.isEmpty())
        m_nearby.remove(found.id);
    else if (m_nearby.contains(found.id) || m_nearby.size() < MostNearby)
        m_nearby.insert(found.id, found);
    updateLists();
}

// --- Connections

void DeviceSync::takeConnection(qintptr descriptor) {
    PeerConnection *connection = newConnection();
    const bool accepted = connection->accept(descriptor);
    const auto fromSameAddress = std::count_if(m_strangers.cbegin(), m_strangers.cend(), [connection](const auto *other) {
        return !other->isOutgoing() && other->address() == connection->address();
    });
    if (!accepted || m_strangers.size() > MostStrangers || fromSameAddress > MostFromOneAddress
        || !isOnLocalNetwork(connection->address()))
        connection->abort();
}

// Everyone is a stranger until hello shows that it is one of the user's devices.
PeerConnection *DeviceSync::newConnection() {
    auto *connection = new PeerConnection(m_identity, this);
    m_strangers << connection;
    connect(connection, &PeerConnection::secured, this, [this, connection] { greet(connection); });
    connect(connection, &PeerConnection::received, this,
            [this, connection](const QCborMap &message) { handle(connection, message); });
    connect(connection, &PeerConnection::closed, this, [this, connection] { connectionClosed(connection); });
    QTimer::singleShot(StrangerLimitMs, connection, [this, connection] {
        if (m_strangers.contains(connection) && m_pairing.connection != connection)
            connection->abort();
    });
    return connection;
}

void DeviceSync::greet(PeerConnection *connection) {
    const QString id = connection->peerId();
    const bool wrongDevice = (m_pairing.connection == connection && m_pairing.asking && m_pairing.id != id)
        || std::any_of(m_devices.keyValueBegin(), m_devices.keyValueEnd(), [&](const auto &device) {
               return device.second.attempt == connection && device.first != id;
           });
    if (wrongDevice || id == m_identity.id()) {
        connection->abort();
        return;
    }
    QCborMap hello = messageOf(Hello);
    hello.insert(Version, ProtocolVersion);
    if (mayKnowOurName(connection)) {
        hello.insert(Name, m_options.name);
        hello.insert(Kind, DeviceKind::nameOf(m_options.kind));
    }
    hello.insert(Known, m_devices.contains(id));
    hello.insert(Friends, true);
    connection->send(hello);
}

// A device that does not want to be listed tells strangers nothing about itself, unless
// the user is adding that one.
bool DeviceSync::mayKnowOurName(const PeerConnection *connection) const {
    const bool asked = m_pairing.asking && m_pairing.connection == connection;
    return m_discoverable || asked || m_devices.contains(connection->peerId());
}

void DeviceSync::handle(PeerConnection *connection, const QCborMap &message) {
    const QString id = connection->peerId();
    const auto device = m_devices.constFind(id);
    if (message.value(Type).toString() == Hello)
        handleHello(connection, message);
    else if (device != m_devices.constEnd() && device->connection == connection)
        handleFromDevice(id, message);
    else
        handlePairing(connection, message);
}

void DeviceSync::handleHello(PeerConnection *connection, const QCborMap &message) {
    const QString id = connection->peerId();
    if (message.value(Version).toInteger() != ProtocolVersion) {
        connection->abort();
        return;
    }
    const QString name = DeviceFinder::cleanName(message.value(Name).toString());
    const DeviceKind::Kind kind = DeviceKind::fromName(message.value(Kind).toString());
    const bool knowsUs = message.value(Known).toBool();
    if (m_devices.contains(id) && knowsUs) {
        if (!name.isEmpty())
            m_devices[id].name = name;
        m_devices[id].kind = kind;
        adopt(id, connection);
        return;
    }
    connection->setProperty("kind", kind);
    // It removed us while we were away. Its key proves that this is really it.
    if (m_devices.contains(id))
        forgetDevice(id);
    if (m_pairing.connection == connection && m_pairing.asking && !m_pairing.committed) {
        if (m_pairing.isFriend && !message.value(Friends).toBool()) {
            endPairing(QT_TR_NOOP("%1 has an older Clippie. Update it there first."));
            return;
        }
        m_pairing.committed = true;
        connection->send(messageOf(m_pairing.isFriend ? Befriend : Commit, PairingCode::commitment(m_pairing.number)));
    } else if (!name.isEmpty()) {
        connection->setProperty("name", name);
    }
}

void DeviceSync::connectionClosed(PeerConnection *connection) {
    m_strangers.removeOne(connection);
    connection->deleteLater();
    for (auto it = m_devices.begin(); it != m_devices.end(); ++it) {
        Device &device = *it;
        if (device.attempt == connection)
            device.attempt = nullptr;
        else if (device.connection == connection)
            device.connection = nullptr;
        else
            continue;
        if (!device.connection) {
            // What was not confirmed goes again, oldest first.
            device.confirmLimit->stop();
            device.waiting = device.unconfirmed.values() + device.waiting;
            device.unconfirmed.clear();
            device.sender->setAway();
            device.receiver->connectionLost();
            if (device.retries < int(std::size(RetryDelaysMs)))
                device.retry->start(RetryDelaysMs[device.retries++]);
        }
    }
    if (m_pairing.connection == connection) {
        const bool answered = !m_pairing.code.isEmpty();
        if (m_pairing.agreedHere || m_pairing.agreedThere)
            endPairing(QT_TR_NOOP("%1 did not answer."));
        else if (!m_pairing.asking)
            endPairing();
        else
            endPairing(answered ? QT_TR_NOOP("%1 did not accept. You can ask again in half a minute.")
                                : QT_TR_NOOP("%1 could not be reached. Its firewall may be blocking Clippie."));
    }
    updateLists();
}

// --- The user's devices

void DeviceSync::connectDevice(const QString &id) {
    Device &device = m_devices[id];
    if (device.connection || device.attempt || device.address.isNull() || !device.port)
        return;
    device.retry->stop();
    device.attempt = newConnection();
    device.attempt->connectTo(device.address, device.port);
}

// Packets can be faked, and one that points at a server that never answers would keep the
// real device waiting until that attempt ends.
void DeviceSync::dropStuckAttempt(Device &device, const FoundDevice &found) {
    const PeerConnection *attempt = device.attempt;
    if (!attempt || attempt->age() < StuckMs || (attempt->address() == found.address && attempt->port() == found.port))
        return;
    std::exchange(device.attempt, nullptr)->abort();
}

// Both devices often call each other at the same moment. Both must keep the same
// connection, so then the one started by the lowest id stays. An older one may
// be left over from before a device lost its network, so there the new one wins.
bool DeviceSync::keepsNew(const PeerConnection &current, const PeerConnection &other) const {
    if (current.age() > SameMomentMs || current.isOutgoing() == other.isOutgoing())
        return true;
    const bool weAreLowest = m_identity.id() < other.peerId();
    return other.isOutgoing() == weAreLowest;
}

void DeviceSync::adopt(const QString &id, PeerConnection *connection) {
    Device &device = m_devices[id];
    if (device.attempt == connection)
        device.attempt = nullptr;
    if (PeerConnection *current = device.connection; current && current != connection) {
        if (!keepsNew(*current, *connection)) {
            connection->finish();
            return;
        }
        device.connection = connection;
        device.waiting = device.unconfirmed.values() + device.waiting;
        device.unconfirmed.clear();
        device.sender->setAway();
        device.receiver->connectionLost();
        current->finish();
    }
    device.connection = connection;
    // Only now is the address known to be right. The port is that of the listening side.
    device.address = connection->address();
    if (connection->isOutgoing())
        device.port = connection->port();
    device.retries = 0;
    device.toldWhatItTakes = false;
    device.toldSync = false;
    device.retry->stop();
    m_strangers.removeOne(connection);
    connection->setTrusted();
    connection->send(messageOf(Bar, BarSide::nameOf(m_barSide)));
    connection->send(messageOf(Color, m_accent));
    // As one text: the first Android apps end the connection over a list.
    connection->send(messageOf(Takes, Image + u' ' + Files));
    connection->send(messageOf(Sync, device.sync));
    saveDevices();
    updateLists();
}

void DeviceSync::handleFromDevice(const QString &id, const QCborMap &message) {
    Device &device = m_devices[id];
    const QString type = message.value(Type).toString();
    if (type == Sync) {
        device.syncThere = message.value(Value).toBool();
        device.toldSync = true;
        // Only now is it known whether it wants what was copied in the meantime.
        if (!device.syncThere)
            device.waiting.clear();
        sendWaiting(device);
        // An older Clippie knows no images, also when a newer one was there before.
        if (!device.toldWhatItTakes)
            device.takes.clear();
        if (!device.syncThere || !device.takes.contains(Image))
            device.sender->forget();
        if (device.syncThere)
            device.sender->setReady();
        updateLists();
    } else if (type == Bar) {
        const Qt::Edge side = BarSide::fromName(message.value(Value).toString());
        if (std::exchange(device.barSide, side) == side)
            return;
        saveDevices();
        updateLists();
    } else if (type == Color) {
        const QString accent = HexColor::normalized(message.value(Value).toString());
        if (std::exchange(device.accent, accent) == accent)
            return;
        saveDevices();
        updateLists();
    } else if (type == Takes) {
        device.toldWhatItTakes = true;
        QStringList takes;
        for (const QLatin1StringView kind : {Image, Files})
            if (message.value(Value).toString().split(u' ').contains(kind))
                takes << kind;
        if (std::exchange(device.takes, takes) != takes)
            saveDevices();
    } else if (type == Large) {
        device.receiver->announced(message, device.sync && m_takesCopies, device.isFriend);
    } else if (type == Part) {
        if (!device.receiver->partArrived(message))
            device.connection->abort();
    } else if (type == Stop) {
        device.receiver->stopped(message);
    } else if (type == Next || type == Refuse) {
        device.sender->handle(message);
    } else if (type == Copy) {
        const QString text = message.value(Value).toString();
        const bool late = message.value(Late).toBool();
        const bool wanted = device.sync && isUsable(text);
        QCborMap confirmation = messageOf(Confirm);
        confirmation.insert(Sequence, message.value(Sequence));
        device.connection->send(confirmation);
        if (!wanted)
            return;
        if (!late)
            copiedHere();
        emit copyReceived(text, late, device.kind, device.barSide, device.accent, device.friendName());
    } else if (type == Offer) {
        if (!device.sync)
            return;
        device.wantedSequence = message.value(Sequence).toInteger();
        device.wantedAt = QDateTime::currentMSecsSinceEpoch();
        QCborMap answer = messageOf(Want);
        answer.insert(Sequence, *device.wantedSequence);
        device.connection->send(answer);
    } else if (type == Want) {
        const auto offer = m_privateOffers.constFind(offerFor(id, device));
        if (offer == m_privateOffers.constEnd() || !isWithinOfferLimit(offer->offeredAt) || !mayHavePrivate(device)
            || message.value(Sequence).toInteger() != offer->sequence)
            return;
        QCborMap copy = messageOf(PrivateCopy, offer->text);
        copy.insert(Sequence, offer->sequence);
        device.connection->send(copy);
        if (device.isFriend)
            m_privateOffers.erase(offer);
    } else if (type == PrivateCopy) {
        const QString text = message.value(Value).toString();
        // This device may have slept since it asked, and then the password is old.
        const auto wanted = std::exchange(device.wantedSequence, std::nullopt);
        const bool inTime = wanted && message.value(Sequence).toInteger() == *wanted && isWithinOfferLimit(device.wantedAt);
        if (!inTime || !device.sync || !isUsable(text))
            return;
        copiedHere();
        emit privateCopyReceived(text, device.kind, device.barSide, device.accent, device.friendName());
    } else if (type == Confirm) {
        device.sender->handle(message);
        device.unconfirmed.remove(message.value(Sequence).toInteger());
        watchAnswers(device);
    } else if (type == Remove) {
        forgetDevice(id);
    }
}

void DeviceSync::share(const QString &text) {
    forgetPrivateCopy(); // It would arrive after this newer copy and replace it.
    copiedHere();
    const auto ids = m_devices.keys();
    for (const QString &id : ids) {
        if (Device &device = m_devices[id]; device.syncs())
            sendOrKeep(id, device, text);
    }
}

void DeviceSync::sendOrKeep(const QString &id, Device &device, const QString &text) {
    if (device.connection) {
        sendCopy(device, text, false);
        return;
    }
    device.waiting.removeAll(text);
    device.waiting << text;
    if (device.waiting.size() > MostWaitingCopies)
        device.waiting.removeFirst();
    connectDevice(id);
}

void DeviceSync::shareImage(const QByteArray &png) {
    forgetPrivateCopy();
    const auto ids = m_devices.keys();
    for (const QString &id : ids) {
        const Device &device = m_devices[id];
        if (!device.syncs() || !device.takes.contains(Image))
            continue;
        device.sender->addImage(png);
        connectDevice(id);
    }
}

void DeviceSync::shareFiles(const ClipFiles &files) {
    forgetPrivateCopy();
    for (const Device &device : std::as_const(m_devices))
        if (device.syncs() && device.takes.contains(Files))
            device.sender->addFiles(files.paths);
}

void DeviceSync::forgetFiles() {
    for (const Device &device : std::as_const(m_devices))
        if (!device.isFriend)
            device.sender->forgetFiles();
}

void DeviceSync::copiedHere() {
    for (const Device &device : std::as_const(m_devices)) {
        device.receiver->overtake();
        if (!device.isFriend) // It never gets that newer copy.
            device.sender->overtake();
    }
}

// The limit starts again with each answer, since a large copy takes many.
void DeviceSync::watchAnswers(const Device &device) {
    if (device.unconfirmed.isEmpty() && !device.sender->awaitsAnswer())
        device.confirmLimit->stop();
    else
        device.confirmLimit->start();
}

bool DeviceSync::mayHavePrivate(const Device &device) {
    return device.connection && (device.isFriend || (device.syncs() && device.sharesPrivate));
}

// Messages of their own, so a password can never end up among the copies that
// wait or are sent again, and a Clippie that does not know them ignores them.
void DeviceSync::sharePrivate(const QString &text) {
    copiedHere();
    offerPrivate(text, {});
}

void DeviceSync::offerPrivate(const QString &text, const QString &friendId) {
    const qint64 sequence = ++m_lastCopy;
    m_privateOffers.insert(friendId, {text, sequence, QDateTime::currentMSecsSinceEpoch()});
    QTimer::singleShot(OfferLimitMs, this, [this, friendId, sequence] {
        // Another one can be on offer by now. That one replaces this on the clipboard there anyway.
        if (m_privateOffers.value(friendId).sequence != sequence)
            return;
        m_privateOffers.remove(friendId);
        if (!friendId.isEmpty() && m_devices.contains(friendId))
            emit friendMissedCopy(LargeCopySender::NotArrived);
    });
    QCborMap offer = messageOf(Offer);
    offer.insert(Sequence, sequence);
    for (auto it = m_devices.constBegin(); it != m_devices.constEnd(); ++it)
        if (offerFor(it.key(), *it) == friendId && mayHavePrivate(*it))
            it->connection->send(offer);
}

// One for a friend stays: it has nothing to do with what the own devices get.
void DeviceSync::forgetPrivateCopy() {
    m_privateOffers.remove({});
}

DeviceSync::Device *DeviceSync::friendsDevice(const QString &id) {
    const auto device = m_devices.find(id);
    return device != m_devices.end() && device->isFriend ? &*device : nullptr;
}

void DeviceSync::sendTo(const QString &id, const QString &text) {
    Device *device = friendsDevice(id);
    if (!device || !isUsable(text))
        return;
    device->sender->overtake();
    sendOrKeep(id, *device, text);
}

void DeviceSync::sendImageTo(const QString &id, const QByteArray &png) {
    if (const Device *device = friendsDevice(id)) {
        device->sender->addImage(png);
        connectDevice(id);
    }
}

void DeviceSync::sendFilesTo(const QString &id, const ClipFiles &files) {
    const Device *device = friendsDevice(id);
    if (!device)
        return;
    if (device->connection && device->toldSync && device->takes.contains(Files))
        device->sender->addFiles(files.paths);
    else
        emit friendMissedCopy(LargeCopySender::NotArrived);
}

void DeviceSync::sendPrivateTo(const QString &id, const QString &text) {
    const Device *device = friendsDevice(id);
    if (!device)
        return;
    device->sender->overtake();
    if (device->connection)
        offerPrivate(text, id);
    else
        emit friendMissedCopy(LargeCopySender::NotArrived);
}

void DeviceSync::sendWaiting(Device &device) {
    const QStringList waiting = std::exchange(device.waiting, {});
    for (const QString &text : waiting)
        sendCopy(device, text, true);
}

void DeviceSync::sendCopy(Device &device, const QString &text, bool late) {
    if (!device.connection) { // It broke while an earlier copy was being sent.
        device.waiting << text;
        return;
    }
    const qint64 sequence = ++m_lastCopy;
    QCborMap message = messageOf(Copy, text);
    message.insert(Sequence, sequence);
    message.insert(Late, late);
    device.unconfirmed.insert(sequence, text);
    device.connection->send(message);
    if (!device.confirmLimit->isActive())
        device.confirmLimit->start();
}

void DeviceSync::forgetWaitingCopies() {
    for (Device &device : m_devices)
        forgetCopies(device);
}

// Also those on their way, or they would go again after a lost connection.
void DeviceSync::forgetCopies(Device &device) {
    device.waiting.clear();
    device.unconfirmed.clear();
    device.sender->forget();
    device.confirmLimit->stop();
}

void DeviceSync::setSync(const QString &id, bool sync) {
    const auto device = m_devices.find(id);
    if (device == m_devices.end() || device->isFriend || device->sync == sync)
        return;
    device->sync = sync;
    forgetCopies(*device);
    device->receiver->forget();
    if (device->connection)
        device->connection->send(messageOf(Sync, sync));
    saveDevices();
    updateLists();
}

void DeviceSync::setSharesPrivate(const QString &id, bool shares) {
    const auto device = m_devices.find(id);
    if (device == m_devices.end() || device->isFriend || device->sharesPrivate == shares)
        return;
    device->sharesPrivate = shares;
    saveDevices();
    updateLists();
}

void DeviceSync::remove(const QString &id) {
    const auto device = m_devices.find(id);
    if (device == m_devices.end())
        return;
    if (PeerConnection *connection = std::exchange(device->connection, nullptr)) {
        // The other side closes once it has read this. Closing here could drop the
        // message, when a copy from there is still on its way.
        disconnect(connection, &PeerConnection::received, this, nullptr);
        connection->send(messageOf(Remove));
        QTimer::singleShot(GoodbyeLimitMs, connection, &PeerConnection::abort);
    }
    forgetDevice(id);
    m_finder.callOut(); // It may be listed as nearby again.
}

DeviceSync::Device &DeviceSync::createDevice(const QString &id, const QString &name) {
    Device &device = m_devices[id];
    device.name = name;
    device.retry = new QTimer(this);
    device.retry->setSingleShot(true);
    connect(device.retry, &QTimer::timeout, this, [this, id] { connectDevice(id); });
    device.confirmLimit = new QTimer(this);
    device.confirmLimit->setSingleShot(true);
    device.confirmLimit->setInterval(ConfirmLimitMs);
    connect(device.confirmLimit, &QTimer::timeout, this, [this, id] {
        if (PeerConnection *connection = m_devices.value(id).connection)
            connection->abort();
    });
    addLargeCopies(id, device);
    return device;
}

void DeviceSync::addLargeCopies(const QString &id, Device &device) {
    const auto send = [this, id](const QCborMap &message) {
        if (PeerConnection *connection = m_devices.value(id).connection)
            connection->send(message);
    };
    device.sender = new LargeCopySender({send, [this] { return ++m_lastCopy; }}, this);
    connect(device.sender, &LargeCopySender::answerAwaited, this, [this, id] {
        if (const Device waiting = m_devices.value(id); waiting.confirmLimit && !waiting.confirmLimit->isActive())
            waiting.confirmLimit->start();
    });
    connect(device.sender, &LargeCopySender::answered, this, [this, id] {
        if (const Device answering = m_devices.value(id); answering.confirmLimit)
            watchAnswers(answering);
    });
    connect(device.sender, &LargeCopySender::notSent, this, [this, id](LargeCopySender::Problem problem, bool isImage) {
        if (m_devices.value(id).isFriend)
            emit friendMissedCopy(problem);
        else if (!isImage) // The user did not send that one on purpose.
            emit filesNotSent(problem);
    });

    device.receiver = new LargeCopyReceiver(m_receivedFiles, send, this);
    const auto arrived = [this, id](bool late) {
        const Device sender = m_devices.value(id);
        // What comes next from the same device is newer than this.
        for (const Device &device : std::as_const(m_devices)) {
            if (late)
                break;
            if (device.receiver != sender.receiver)
                device.receiver->overtake();
            if (!device.isFriend)
                device.sender->overtake();
        }
        if (!late || sender.isFriend)
            emit largeCopyArrived(sender.kind, sender.barSide, sender.accent, sender.friendName());
    };
    connect(device.receiver, &LargeCopyReceiver::imageArrived, this, [this, id, arrived](const ClipImage &image, bool late) {
        emit imageReceived(image, late, m_devices.value(id).isFriend);
        arrived(late);
    });
    connect(device.receiver, &LargeCopyReceiver::filesArrived, this, [this, id, arrived](const ClipFiles &files, bool late) {
        emit filesReceived(files, late, m_devices.value(id).isFriend);
        arrived(late);
    });
}

void DeviceSync::forgetDevice(const QString &id) {
    const Device device = m_devices.take(id);
    delete device.retry;
    delete device.confirmLimit;
    delete device.sender;
    delete device.receiver;
    for (PeerConnection *connection : {device.connection, device.attempt}) {
        if (connection && connection != m_pairing.connection)
            connection->finish();
    }
    saveDevices();
    updateNetwork();
    updateLists();
}

// --- Pairing

void DeviceSync::ask(const QString &id, bool isFriend) {
    const auto found = m_nearby.constFind(id);
    if (found == m_nearby.constEnd() || m_pairing.asking)
        return;
    if (m_pairing.connection)
        endPairing(); // What the user asks for goes before a stranger's question.
    setProblem(nullptr);
    m_pairing = {};
    m_pairing.id = id;
    m_pairing.name = found->name;
    m_pairing.isFriend = isFriend;
    m_pairing.asking = true;
    m_pairing.number = PairingCode::randomNumber();
    m_pairing.connection = newConnection();
    m_pairingLimit.start(PairingLimitMs);
    emit pairingChanged();
    m_pairing.connection->connectTo(found->address, found->port);
}

void DeviceSync::handlePairing(PeerConnection *connection, const QCborMap &message) {
    const QString type = message.value(Type).toString();
    const QByteArray value = message.value(Value).toByteArray();
    const bool current = m_pairing.connection == connection;
    // A commitment is a hash, which has the same size as the numbers.
    const bool rightSize = value.size() == PairingCode::NumberSize;
    if ((type == Commit || type == Befriend) && rightSize && !current && !connection->isOutgoing()) {
        const QString name = connection->property("name").toString();
        const bool resting = m_lastRefusal.isValid() && m_lastRefusal.elapsed() < RefusalRestMs;
        if (m_pairing.connection || resting || name.isEmpty() || !m_discoverable) {
            connection->send(messageOf(Decline));
            connection->finish();
            return;
        }
        m_pairing = {connection, connection->peerId(), name, PairingCode::randomNumber(), value, type == Befriend, {}};
        m_pairingLimit.start(RevealLimitMs);
        connection->send(messageOf(Number, m_pairing.number));
    } else if (type == Number && rightSize && current && m_pairing.committed && m_pairing.code.isEmpty()) {
        // Its number must come after our commitment, or it could choose one that gives the code it wants.
        m_pairing.code = PairingCode::codeFor({m_identity.id(), m_pairing.number}, {m_pairing.id, value});
        connection->send(messageOf(Reveal, m_pairing.number));
        emit pairingChanged();
    } else if (type == Reveal && rightSize && current && !m_pairing.asking && m_pairing.code.isEmpty()) {
        if (PairingCode::commitment(value) != m_pairing.commitment) {
            connection->abort();
            return;
        }
        m_pairing.code = PairingCode::codeFor({m_pairing.id, value}, {m_identity.id(), m_pairing.number});
        m_pairingLimit.start(PairingLimitMs);
        emit pairingChanged();
    } else if (type == Accept && current && !m_pairing.code.isEmpty() && !m_pairing.agreedThere
               && (m_pairing.asking || m_pairing.agreedHere)) {
        m_pairing.agreedThere = true;
        m_pairingLimit.start(PairingLimitMs);
        emit pairingChanged();
        finishPairing();
    } else if (type == Decline && current && m_pairing.asking) {
        endPairing(QT_TR_NOOP("%1 did not accept. You can ask again in half a minute."));
    } else {
        connection->abort();
    }
}

void DeviceSync::acceptRequest() {
    if (requestName().isEmpty())
        return;
    m_pairing.agreedHere = true;
    m_pairingLimit.start(PairingLimitMs);
    m_pairing.connection->send(messageOf(Accept));
    emit pairingChanged();
}

void DeviceSync::confirmAdding() {
    if (!confirming())
        return;
    m_pairing.agreedHere = true;
    m_pairing.connection->send(messageOf(Accept));
    finishPairing();
}

void DeviceSync::finishPairing() {
    if (m_pairing.agreedHere && m_pairing.agreedThere)
        addPairedDevice();
}

void DeviceSync::declineRequest() {
    if (requestName().isEmpty())
        return;
    m_pairing.connection->send(messageOf(Decline));
    endPairing();
}

void DeviceSync::cancelAdding() {
    if (m_pairing.asking)
        endPairing();
}

void DeviceSync::addPairedDevice() {
    PeerConnection *connection = m_pairing.connection;
    const QString id = connection->peerId();
    const FoundDevice found = m_nearby.take(id);
    Device &device = createDevice(id, m_pairing.name);
    device.isFriend = m_pairing.isFriend;
    device.kind = connection->property("kind").value<DeviceKind::Kind>();
    device.address = connection->address();
    device.port = found.port ? found.port : m_options.port;
    m_pairing = {};
    m_pairingLimit.stop();
    updateNetwork(); // A device that hides may not be listening yet.
    adopt(id, connection);
    emit pairingChanged();
}

void DeviceSync::endPairing(const char *problem) {
    const Pairing ended = std::exchange(m_pairing, {});
    m_pairingLimit.stop();
    if (ended.connection)
        ended.connection->finish();
    if (!ended.asking)
        m_lastRefusal.start();
    if (problem)
        setProblem(problem, ended.name);
    emit pairingChanged();
}

// --- What is saved and shown

void DeviceSync::setProblem(const char *problem, const QString &name) {
    m_problem = problem;
    m_problemName = name;
    emit problemChanged();
}

void DeviceSync::loadDevices() {
    QSettings file(m_options.folder + QStringLiteral("/devices.ini"), QSettings::IniFormat);
    const QStringList groups = file.childGroups();
    for (const QString &group : groups) {
        const bool isFriend = group.startsWith(FriendGroup);
        const QString id = isFriend ? group.sliced(FriendGroup.size()) : group;
        if (!DeviceIdentity::isId(id))
            continue;
        file.beginGroup(group);
        Device &device = createDevice(id, DeviceFinder::cleanName(file.value("name").toString()));
        device.isFriend = isFriend;
        device.kind = DeviceKind::fromName(file.value("kind").toString());
        device.barSide = BarSide::fromName(file.value("bar").toString());
        device.accent = HexColor::normalized(file.value("color").toString());
        device.takes = file.value("takes").toStringList();
        device.sync = file.value("sync", true).toBool();
        device.sharesPrivate = file.value("sharesPrivate", true).toBool();
        device.address = QHostAddress(file.value("address").toString());
        device.port = quint16(file.value("port").toUInt());
        file.endGroup();
    }
    updateLists();
}

void DeviceSync::saveDevices() const {
    const QString path = m_options.folder + QStringLiteral("/devices.ini");
    createPrivateFile(path); // Saving keeps the permissions of the file it replaces.
    QSettings file(path, QSettings::IniFormat);
    file.clear();
    for (auto it = m_devices.constBegin(); it != m_devices.constEnd(); ++it) {
        file.beginGroup(it->isFriend ? FriendGroup + it.key() : it.key());
        file.setValue("name", it->name);
        file.setValue("kind", DeviceKind::nameOf(it->kind));
        file.setValue("bar", BarSide::nameOf(it->barSide));
        file.setValue("color", it->accent);
        file.setValue("takes", it->takes);
        file.setValue("sync", it->sync);
        file.setValue("sharesPrivate", it->sharesPrivate);
        file.setValue("address", it->address.toString());
        file.setValue("port", it->port);
        file.endGroup();
    }
}

void DeviceSync::updateLists() {
    QList<DeviceEntry> yours, friends;
    for (auto it = m_devices.constBegin(); it != m_devices.constEnd(); ++it) {
        const auto status = !it->connection || !it->toldSync ? DeviceList::NotConnected
                          : it->syncThere                    ? DeviceList::Connected
                                                             : DeviceList::TurnedOffThere;
        (it->isFriend ? friends : yours) << DeviceEntry{it.key(), it->name, status, it->sync, it->sharesPrivate, it->kind, it->barSide, it->accent};
    }
    QList<DeviceEntry> nearby;
    for (const FoundDevice &found : std::as_const(m_nearby))
        nearby << DeviceEntry{found.id, found.name, DeviceList::NotConnected, false, false, found.kind, found.barSide, found.accent};
    for (QList<DeviceEntry> *list : {&yours, &friends, &nearby})
        std::stable_sort(list->begin(), list->end(), [](const DeviceEntry &a, const DeviceEntry &b) {
            return a.name.localeAwareCompare(b.name) < 0;
        });
    m_yours.setDevices(yours);
    m_friends.setDevices(friends);
    m_nearbyList.setDevices(nearby);
}
