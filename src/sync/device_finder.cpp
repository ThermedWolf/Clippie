#include "device_finder.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkDatagram>
#include <QNetworkInterface>

#include "bar_side.h"
#include "hex_color.h"
#include "device_identity.h"

namespace {
constexpr int ProtocolVersion = 1;
constexpr qsizetype LargestPacket = 1024;
constexpr int Repeats = 2;
constexpr int RepeatMs = 1200;
// One answer serves everyone who asked in this time.
constexpr int AnswerDelayMs = 150;
// Anyone on the network can send packets without end. Beyond this many in one go the rest
// waits, or the interface would stand still for as long as they keep coming.
constexpr int MostAtOnce = 50;
constexpr int RestMs = 100;
// Reaches a Clippie of another user on this same computer.
const QHostAddress ThisComputer(QStringLiteral("127.255.255.255"));
} // namespace

DeviceFinder::DeviceFinder(quint16 port, DeviceKind::Kind kind, QObject *parent)
    : QObject(parent), m_port(port), m_kind(kind) {
    connect(&m_socket, &QUdpSocket::readyRead, this, &DeviceFinder::readPackets);
    m_rest.setSingleShot(true);
    m_rest.setInterval(RestMs);
    connect(&m_rest, &QTimer::timeout, this, &DeviceFinder::readPackets);
    m_repeat.setSingleShot(true);
    m_repeat.setInterval(RepeatMs);
    connect(&m_repeat, &QTimer::timeout, this, [this] {
        broadcast(true);
        if (--m_repeatsLeft > 0)
            m_repeat.start();
    });
    m_answer.setSingleShot(true);
    m_answer.setInterval(AnswerDelayMs);
    connect(&m_answer, &QTimer::timeout, this, [this] { broadcast(false); });
}

bool DeviceFinder::start(const QString &id, quint16 connectionPort) {
    m_id = id;
    m_connectionPort = connectionPort;
    return m_socket.state() == QAbstractSocket::BoundState
        || m_socket.bind(QHostAddress::AnyIPv4, m_port, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
}

void DeviceFinder::stop() {
    m_repeat.stop();
    m_answer.stop();
    m_rest.stop();
    m_socket.close();
}

void DeviceFinder::callOut() {
    if (m_socket.state() != QAbstractSocket::BoundState)
        return;
    broadcast(true);
    m_repeatsLeft = Repeats;
    m_repeat.start();
}

QByteArray DeviceFinder::packetFor(const FoundDevice &device, bool asks) {
    QJsonObject packet{{"clippie", ProtocolVersion}, {"id", device.id}, {"port", device.port}, {"asks", asks}};
    // A device that does not want to be listed tells nothing about itself.
    if (!device.name.isEmpty()) {
        packet.insert("name", device.name);
        packet.insert("kind", DeviceKind::nameOf(device.kind));
        packet.insert("bar", BarSide::nameOf(device.barSide));
        packet.insert("color", device.accent);
    }
    return QJsonDocument(packet).toJson(QJsonDocument::Compact);
}

FoundDevice DeviceFinder::readPacket(const QByteArray &packet, bool *asks) {
    if (packet.size() > LargestPacket)
        return {};
    const QJsonObject fields = QJsonDocument::fromJson(packet).object();
    const QString id = fields.value("id").toString();
    const int port = fields.value("port").toInt();
    if (fields.value("clippie").toInt() != ProtocolVersion || !DeviceIdentity::isId(id) || port < 1 || port > 65535)
        return {};
    if (asks)
        *asks = fields.value("asks").toBool();
    return {id, cleanName(fields.value("name").toString()), {}, quint16(port),
            DeviceKind::fromName(fields.value("kind").toString()), BarSide::fromName(fields.value("bar").toString()),
            HexColor::normalized(fields.value("color").toString())};
}

// Names come from strangers: no line breaks, hidden characters or endless
// text, and no "%", which would be filled in when the name is put in a sentence.
QString DeviceFinder::cleanName(const QString &name) {
    QString clean;
    for (const QChar c : name)
        if (c.isPrint() && c != u'%')
            clean += c;
    return clean.simplified().left(LongestName);
}

void DeviceFinder::readPackets() {
    if (m_rest.isActive())
        return;
    for (int count = 0; m_socket.hasPendingDatagrams(); ++count) {
        if (count == MostAtOnce) {
            m_rest.start();
            return;
        }
        const QNetworkDatagram datagram = m_socket.receiveDatagram(LargestPacket + 1);
        bool asks = false;
        FoundDevice device = readPacket(datagram.data(), &asks);
        if (device.id.isEmpty() || device.id == m_id)
            continue;
        device.address = datagram.senderAddress();
        if (asks && !m_answer.isActive())
            m_answer.start();
        emit found(device);
    }
}

void DeviceFinder::broadcast(bool asks) {
    const QByteArray packet = packetFor({m_id, m_name, {}, m_connectionPort, m_kind, m_barSide, m_accent}, asks);
    m_socket.writeDatagram(packet, ThisComputer, m_port);
    const auto networks = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &network : networks) {
        constexpr auto needed = QNetworkInterface::IsRunning | QNetworkInterface::CanBroadcast;
        if ((network.flags() & needed) != needed)
            continue;
        const auto entries = network.addressEntries();
        for (const QNetworkAddressEntry &entry : entries)
            if (!entry.broadcast().isNull())
                m_socket.writeDatagram(packet, entry.broadcast(), m_port);
    }
}
