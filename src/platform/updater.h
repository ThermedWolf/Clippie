#pragma once

#include <QCryptographicHash>
#include <QFile>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QtQmlIntegration/qqmlintegration.h>
#include <optional>

#include "release.h"

class QNetworkReply;

// Looks for a newer Clippie on GitHub, and installs it when the user agrees: through
// pacman on Arch Linux, apt on Ubuntu, and with Clippie's own installer on Windows.
class Updater : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(State state READ state NOTIFY changed)
    // The question is in the bar, or its answer is being carried out there.
    Q_PROPERTY(bool asking READ asking NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    // How much of the download is there.
    Q_PROPERTY(int percent READ percent NOTIFY changed)

public:
    // SystemTooOld: the new version needs newer system packages than this computer has.
    enum State { Idle, Available, Downloading, Installing, Failed, SystemTooOld };
    Q_ENUM(State)

    struct Options {
        QString currentVersion;
        // For the download. Emptied at every check.
        QString folder;
        // Tests pass their own server, and stand-ins for pacman, apt-get and pkexec.
        QUrl latestRelease{QStringLiteral("https://api.github.com/repos/ThermedWolf/Clippie/releases/latest")};
        QString elevate = QStringLiteral("pkexec");
        // Whether packages are Debian's, as on Ubuntu, and not pacman's.
        bool debian = usesDebianPackages();
        // Their full paths, because they also run as administrator.
        QString aptGet = QStringLiteral("/usr/bin/apt-get");
        QString pacman = QStringLiteral("/usr/bin/pacman");
        // Where pacman keeps a folder for each installed package.
        QString packages = QStringLiteral("/var/lib/pacman/local");
        // At login the network is often not there yet. After these it gives up until the next start.
        QList<int> retriesMs{30'000, 120'000, 600'000};
    };

    explicit Updater(const Options &options, QObject *parent = nullptr);
    ~Updater() override;

    static bool usesDebianPackages();
    // Only a copy from the Arch or Ubuntu package or the Windows installer can be replaced by a
    // newer one of those, and not one that somebody built.
    static bool canInstall(const QString &program, const QString &version);
    // How the names end of the files that install Clippie on this system.
    static QString fileSuffix(bool debian = usesDebianPackages());

    State state() const { return m_state; }
    bool asking() const { return m_state != Idle; }
    QString version() const { return m_release.version.toString(); }
    int percent() const { return m_percent; }

    void check();
    // Downloads and installs the new version, also after that failed.
    Q_INVOKABLE void accept();
    // Also stops a download. Clippie asks again at the next start.
    Q_INVOKABLE void decline();

signals:
    void changed();
    // The new version is in place, so Clippie has to start again.
    void installed();

private:
    void askGitHub();
    void readAnswer(QNetworkReply *reply);
    void saveArrived();
    void finishDownload(QNetworkReply *reply);
    void install();
    // Only on Linux: the part that needs the password.
    void installChecked();
    bool upgradesOthers(const QByteArray &plan) const;
    void setState(State state);

    Options m_options;
    QNetworkAccessManager m_network;
    Release m_release;
    QPointer<QNetworkReply> m_download;
    QFile m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    // Asks pacman or apt what it would do, without doing it.
    QProcess m_plan;
    QProcess m_process;
    State m_state = Idle;
    int m_percent = 0;
};
