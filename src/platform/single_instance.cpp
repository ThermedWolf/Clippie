#include "single_instance.h"

#include <QDeadlineTimer>
#include <QLocalSocket>
#include <QThread>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
constexpr int ConnectLimitMs = 1000;
// On Windows the command only counts as sent once the running Clippie reads it.
constexpr int AnswerLimitMs = 10000;
constexpr int TryAgainMs = 100;
constexpr qint64 MaxCommandLength = 64;
} // namespace

SingleInstance::SingleInstance(const QString &socketName, const QString &lockPath, QObject *parent)
    : QObject(parent), m_socketName(socketName), m_lock(lockPath) {
    m_lock.setStaleLockTime(0); // However old, it holds until its process is gone.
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
    if (!socket.waitForConnected(ConnectLimitMs))
        return false;
#ifdef Q_OS_WIN
    // The user started this copy, so only it may bring a window forward. Pass that on.
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    socket.write(command + '\n');
    const bool sent = socket.waitForBytesWritten(AnswerLimitMs);
    socket.disconnectFromServer();
    return sent;
}

bool SingleInstance::takeLock() {
    if (m_lock.tryLock())
        return true;
#ifdef Q_OS_WIN
    // Windows ends Clippie at shutdown without cleaning up. The file then names a
    // process number that is in use again, or is cut short. Windows only lets go of
    // the file when no running Clippie holds it, whatever is in there.
    if (m_lock.error() == QLockFile::LockFailedError && m_lock.removeStaleLockFile() && m_lock.tryLock())
        return true;
#endif
    // Without a usable lock file, starting is better than never starting.
    return m_lock.error() != QLockFile::LockFailedError;
}

bool SingleInstance::becomeFirst(const QByteArray &command) {
    const QDeadlineTimer limit(AnswerLimitMs);
    while (!sendToRunning(m_socketName, command)) {
        if (takeLock()) {
            // Nobody else runs, so a socket file left there is from a crash.
            QLocalServer::removeServer(m_socketName);
            if (!m_server.listen(m_socketName))
                qWarning("could not open the command socket; a second launch cannot reach this Clippie");
            return true;
        }
        if (limit.hasExpired()) {
            qWarning("Clippie is already running, but it does not answer");
            return false;
        }
        QThread::msleep(TryAgainMs); // It may still be starting.
    }
    return false;
}
