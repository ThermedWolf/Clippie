#pragma once

#include <QHostAddress>
#include <QObject>
#include <QTimer>
#include <QUdpSocket>

#include "device_kind.h"

// A Clippie seen on the network. Nothing in it is proven yet.
struct FoundDevice {
    QString id;
    QString name; // Empty when it does not want to be listed.
    QHostAddress address;
    quint16 port = 0;
    DeviceKind::Kind kind = DeviceKind::Unknown;
    Qt::Edge barSide = Qt::TopEdge;
    QString accent; // "#RRGGBB", or empty when it did not tell.
};

// Finds other Clippies on the local network. A device calls out when it starts,
// changes network or searches, and the others answer. In between it is silent.
class DeviceFinder : public QObject {
    Q_OBJECT

public:
    static constexpr quint16 DefaultPort = 47653;
    static constexpr qsizetype LongestName = 40;

    explicit DeviceFinder(quint16 port = DefaultPort, DeviceKind::Kind kind = DeviceKind::Unknown, QObject *parent = nullptr);

    bool start(const QString &id, quint16 connectionPort);
    void stop();
    void setName(const QString &name) { m_name = name; }
    void setBarSide(Qt::Edge side) { m_barSide = side; }
    void setAccent(const QString &color) { m_accent = color; }
    // Calls out a few times, because the network may lose a message.
    void callOut();

    static QByteArray packetFor(const FoundDevice &device, bool asks);
    // An invalid packet gives a device without an id.
    static FoundDevice readPacket(const QByteArray &packet, bool *asks = nullptr);
    static QString cleanName(const QString &name);

signals:
    void found(const FoundDevice &device);

private:
    void readPackets();
    void broadcast(bool asks);

    quint16 m_port;
    DeviceKind::Kind m_kind;
    Qt::Edge m_barSide = Qt::TopEdge;
    QString m_accent;
    QUdpSocket m_socket;
    // Runs while packets wait because too many came at once.
    QTimer m_rest;
    QString m_id;
    QString m_name;
    quint16 m_connectionPort = 0;
    QTimer m_repeat;
    int m_repeatsLeft = 0;
    QTimer m_answer;
};
