#include "peer_connection.h"

#include <QCborValue>
#include <QPointer>
#include <QSslConfiguration>
#include <QtEndian>
#ifdef Q_OS_WIN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#endif

#include "device_identity.h"

namespace {

constexpr int HandshakeLimitMs = 10000;

// The system itself notices when a device vanished without saying goodbye, such
// as a laptop that went to sleep. Clippie does not have to wake up for that.
void watchForVanishedPeer(qintptr descriptor) {
    const std::pair<int, int> options[]{{TCP_KEEPIDLE, 120}, {TCP_KEEPINTVL, 15}, {TCP_KEEPCNT, 4}};
    for (const auto &[option, value] : options) {
#ifdef Q_OS_WIN
        setsockopt(SOCKET(descriptor), IPPROTO_TCP, option, reinterpret_cast<const char *>(&value), sizeof value);
#else
        setsockopt(int(descriptor), IPPROTO_TCP, option, &value, sizeof value);
#endif
    }
}

} // namespace

PeerConnection::PeerConnection(const DeviceIdentity &identity, QObject *parent) : QObject(parent) {
    configure(identity);
    m_handshakeLimit.setSingleShot(true);
    m_handshakeLimit.setInterval(HandshakeLimitMs);
    connect(&m_handshakeLimit, &QTimer::timeout, this, &PeerConnection::abort);
    // Nobody signs these certificates. The owner compares the fingerprint instead,
    // and the handshake still proves that the other side has the matching key.
    connect(&m_socket, &QSslSocket::sslErrors, this, [this] { m_socket.ignoreSslErrors(); });
    connect(&m_socket, &QSslSocket::encrypted, this, &PeerConnection::onEncrypted);
    connect(&m_socket, &QSslSocket::readyRead, this, &PeerConnection::readMessages);
    connect(&m_socket, &QSslSocket::disconnected, this, &PeerConnection::close);
    connect(&m_socket, &QSslSocket::errorOccurred, this, &PeerConnection::close);
}

PeerConnection::~PeerConnection() {
    m_socket.disconnect(this); // It still reports its end while the other members are gone.
}

void PeerConnection::configure(const DeviceIdentity &identity) {
    QSslConfiguration configuration = QSslConfiguration::defaultConfiguration();
    configuration.setProtocol(QSsl::TlsV1_3OrLater);
    configuration.setLocalCertificate(identity.certificate());
    configuration.setPrivateKey(identity.key());
    configuration.setPeerVerifyMode(QSslSocket::VerifyPeer);
    configuration.setCaCertificates({});
    // A resumed session would skip showing the certificate.
    configuration.setSslOption(QSsl::SslOptionDisableSessionTickets, true);
    configuration.setSslOption(QSsl::SslOptionDisableSessionSharing, true);
    m_socket.setSslConfiguration(configuration);
}

void PeerConnection::connectTo(const QHostAddress &address, quint16 port) {
    m_outgoing = true;
    m_calledAddress = address;
    m_calledPort = port;
    m_since.start();
    m_handshakeLimit.start();
    m_socket.connectToHostEncrypted(address.toString(), port);
}

bool PeerConnection::accept(qintptr descriptor) {
    if (!m_socket.setSocketDescriptor(descriptor))
        return false;
    m_handshakeLimit.start();
    m_socket.startServerEncryption();
    return true;
}

void PeerConnection::onEncrypted() {
    m_handshakeLimit.stop();
    if (m_socket.peerCertificate().isNull()) {
        abort();
        return;
    }
    m_peerId = DeviceIdentity::idOf(m_socket.peerCertificate());
    m_since.start();
    m_socket.setSocketOption(QAbstractSocket::KeepAliveOption, 1);
    m_socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);
    watchForVanishedPeer(m_socket.socketDescriptor());
    emit secured();
    readMessages(); // Some may have come along with the handshake.
}

// Every message is its length, in four bytes, and then a CBOR map.
void PeerConnection::send(const QCborMap &message) {
    const QByteArray body = message.toCborValue().toCbor();
    QByteArray length(sizeof(quint32), Qt::Uninitialized);
    qToBigEndian(quint32(body.size()), length.data());
    m_socket.write(length + body);
}

void PeerConnection::readMessages() {
    const QPointer<PeerConnection> guard(this);
    while (guard && !m_closed && !m_peerId.isEmpty() && m_socket.bytesAvailable() >= qint64(sizeof(quint32))) {
        const qsizetype length = qFromBigEndian<quint32>(m_socket.peek(sizeof(quint32)).constData());
        if (length > m_largestMessage) {
            abort();
            return;
        }
        if (m_socket.bytesAvailable() < qint64(sizeof(quint32)) + length)
            return;
        m_socket.skip(sizeof(quint32));
        const QCborValue message = QCborValue::fromCbor(m_socket.read(length));
        if (!message.isMap()) {
            abort();
            return;
        }
        emit received(message.toMap());
    }
}

void PeerConnection::finish() {
    m_socket.disconnectFromHost();
}

void PeerConnection::abort() {
    m_socket.abort();
    close();
}

void PeerConnection::close() {
    if (m_closed)
        return;
    m_closed = true;
    m_handshakeLimit.stop();
    emit closed();
}
