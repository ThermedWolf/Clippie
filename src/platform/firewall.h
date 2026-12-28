#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

// Whether ufw, the firewall of Omarchy and Ubuntu, keeps other devices away from
// Clippie, and opening it when the user agrees. Windows asks this by itself.
class Firewall : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    // The question is in the bar, waiting for an answer.
    Q_PROPERTY(bool asking READ asking NOTIFY changed)
    // Known to block; false when the rules cannot be read.
    Q_PROPERTY(bool blocks READ blocks NOTIFY changed)
    // The system is asking for the password.
    Q_PROPERTY(bool working READ working NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
    Q_PROPERTY(int port READ port CONSTANT)

public:
    // Tests pass their own folder, and a stand-in for pkexec.
    explicit Firewall(quint16 port, const QString &folder = QStringLiteral("/etc/ufw"),
                      const QString &elevate = QStringLiteral("pkexec"), QObject *parent = nullptr);

    bool asking() const { return m_asking; }
    bool blocks() const { return m_state == Blocked; }
    bool working() const { return m_process.state() != QProcess::NotRunning; }
    bool failed() const { return m_failed; }
    int port() const { return m_port; }

    // Asks the user, unless the port is open already.
    void ask();
    Q_INVOKABLE void allow();
    Q_INVOKABLE void notNow();
    // Notices rules the user changed outside Clippie.
    Q_INVOKABLE void refresh();

    static bool allows(const QString &rules, quint16 port);

signals:
    void changed();
    // The user answered, so there is no need to ask at the next start.
    void answered();
    void opened();

private:
    enum State { Open, Blocked, Unknown };
    State readState() const;
    void finish(bool succeeded);

    quint16 m_port;
    QString m_folder;
    QString m_elevate;
    QProcess m_process;
    State m_state;
    bool m_asking = false;
    bool m_failed = false;
};
