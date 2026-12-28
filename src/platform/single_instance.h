#pragma once

#include <QLocalServer>
#include <QObject>

// Keeps one Clippie running. A second launch hands its command to the first,
// which also lets any desktop bind a key to `clippie --history`.
class SingleInstance : public QObject {
    Q_OBJECT

public:
    explicit SingleInstance(const QString &socketName, QObject *parent = nullptr);

    // True when another instance is running and accepted the command.
    static bool sendToRunning(const QString &socketName, const QByteArray &command);
    bool listen();

signals:
    void commandReceived(const QByteArray &command);

private:
    QString m_socketName;
    QLocalServer m_server;
};
