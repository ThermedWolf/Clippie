#pragma once

#include <QCryptographicHash>
#include <QHash>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

// Answers like GitHub for one release, on this computer only.
class FakeGitHub : public QTcpServer {
public:
    explicit FakeGitHub(const QString &tag, const QString &fileName, const QByteArray &content) {
        listen(QHostAddress::LocalHost);
        const QByteArray digest = QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex();
        m_answers["/file"] = content;
        m_answers["/latest"] = QStringLiteral(R"({"tag_name": "%1", "assets": [{"name": "%2", "size": %3,
            "digest": "sha256:%4", "browser_download_url": "%5"}]})")
                                   .arg(tag, fileName, QString::number(content.size()), QString::fromLatin1(digest),
                                        url("/file").toString())
                                   .toUtf8();
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *client = nextPendingConnection();
            connect(client, &QTcpSocket::readyRead, client, [this, client] { answer(client); });
            connect(client, &QTcpSocket::disconnected, client, &QObject::deleteLater);
        });
    }

    QUrl url(const char *path) const { return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(serverPort()) + QLatin1String(path)); }
    // As if someone changed the file after it was published.
    void replaceFile(const QByteArray &content) { m_answers["/file"] = content; }
    // Tells the size, and then never sends the file.
    void stallFile() { m_stalls = true; }

private:
    void answer(QTcpSocket *client) {
        if (!client->canReadLine())
            return;
        const QByteArray path = client->readAll().split(' ').value(1);
        const QByteArray content = m_answers.value(path);
        client->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(content.size()) + "\r\n\r\n");
        if (path == "/file" && m_stalls)
            return;
        client->write(content);
        client->disconnectFromHost();
    }

    QHash<QByteArray, QByteArray> m_answers;
    bool m_stalls = false;
};
