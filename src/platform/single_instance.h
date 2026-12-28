#pragma once

#include <QLocalServer>
#include <QLockFile>
#include <QObject>

// Keeps one Clippie running. A second launch hands its command to the first,
// which also lets any desktop bind a key to `clippie --history`.
class SingleInstance : public QObject {
    Q_OBJECT

public:
    SingleInstance(const QString &socketName, const QString &lockPath, QObject *parent = nullptr);

    // True when another instance is running and accepted the command.
    static bool sendToRunning(const QString &socketName, const QByteArray &command);
    // False when another instance is running. That one then has the command, unless
    // it did not answer at all.
    bool becomeFirst(const QByteArray &command);

signals:
    void commandReceived(const QByteArray &command);

private:
    bool takeLock();

    QString m_socketName;
    // Held for as long as this instance runs, also while it is too busy to answer.
    QLockFile m_lock;
    QLocalServer m_server;
};
