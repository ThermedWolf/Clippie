#pragma once

#include <QCborMap>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QObject>
#include <QSslSocket>
#include <QTimer>

class DeviceIdentity;

// One encrypted connection to another Clippie. Both sides prove who they are;
// whether that device is trusted is up to the owner of the connection.
class PeerConnection : public QObject {
    Q_OBJECT

public:
    // Room for the longest copy; a stranger gets far less.
    static constexpr qsizetype LargestMessage = 4 * 1024 * 1024;
    static constexpr qsizetype LargestFromStranger = 4 * 1024;

    explicit PeerConnection(const DeviceIdentity &identity, QObject *parent = nullptr);
    ~PeerConnection() override;

    void connectTo(const QHostAddress &address, quint16 port);
    bool accept(qintptr descriptor);

    bool isOutgoing() const { return m_outgoing; }
    // Proven by the other side; empty until secured().
    QString peerId() const { return m_peerId; }
    // Of an outgoing one also while it is still connecting.
    QHostAddress address() const { return m_outgoing ? m_calledAddress : m_socket.peerAddress(); }
    quint16 port() const { return m_outgoing ? m_calledPort : m_socket.peerPort(); }
    // Since it was secured, and before that since it started calling.
    qint64 age() const { return m_since.elapsed(); }
    void setTrusted() { m_largestMessage = LargestMessage; }

    void send(const QCborMap &message);
    // Closes once everything sent so far is on its way.
    void finish();
    void abort();

signals:
    void secured();
    void received(const QCborMap &message);
    // Comes once, also when the connection never worked.
    void closed();

private:
    void configure(const DeviceIdentity &identity);
    void onEncrypted();
    void readMessages();
    void close();

    QSslSocket m_socket;
    QTimer m_handshakeLimit;
    QElapsedTimer m_since;
    QString m_peerId;
    QHostAddress m_calledAddress;
    quint16 m_calledPort = 0;
    qsizetype m_largestMessage = LargestFromStranger;
    bool m_outgoing = false;
    bool m_closed = false;
};
