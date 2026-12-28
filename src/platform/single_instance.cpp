#include "single_instance.h"

#include <QLocalSocket>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
constexpr int TimeoutMs = 1000;
constexpr qint64 MaxCommandLength = 64;
} // namespace

SingleInstance::SingleInstance(const QString &socketName, QObject *parent)
    : QObject(parent), m_socketName(socketName) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_server.nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            const auto readCommand = [this, client] {
                if (client->canReadLine())
                    emit commandReceived(client->readLine(MaxCommandLength).trimmed());
                else if (client->bytesAvailable() > MaxCommandLength)
                    client->abort();
            };
            connect(client, &QLocalSocket::readyRead, this, readCommand);
            readCommand(); // The command may have arrived before the connection was picked up.
        }
    });
}

bool SingleInstance::sendToRunning(const QString &socketName, const QByteArray &command) {
    QLocalSocket socket;
    socket.connectToServer(socketName);
    if (!socket.waitForConnected(TimeoutMs))
        return false;
#ifdef Q_OS_WIN
    // The user started this copy, so only it may bring a window forward. Pass that on.
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    socket.write(command + '\n');
    const bool sent = socket.waitForBytesWritten(TimeoutMs);
    socket.disconnectFromServer();
    return sent;
}

bool SingleInstance::listen() {
    // Nobody answered on this socket, so a file left there is from a crash.
    QLocalServer::removeServer(m_socketName);
    return m_server.listen(m_socketName);
}
