#include "updater.h"

#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <chrono>

namespace {

using namespace std::chrono_literals;

QNetworkRequest requestFor(const QUrl &url) {
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Clippie"));
    request.setTransferTimeout(30s); // Without any data arriving.
    return request;
}

} // namespace

Updater::Updater(const Options &options, QObject *parent)
    : QObject(parent), m_options(options), m_file(options.folder + QStringLiteral("/clippie-update") + fileSuffix()) {
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (status != QProcess::NormalExit || code != 0)
            return setState(Failed);
        setState(Idle);
        emit installed();
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            setState(Failed);
    });
}

Updater::~Updater() {
    // The user is quitting. An update that ends now must not start Clippie again.
    m_process.disconnect(this);
}

bool Updater::canInstall(const QString &program, const QString &version) {
#ifdef Q_OS_WIN
    Q_UNUSED(version)
    return QFile::exists(QFileInfo(program).absolutePath() + QStringLiteral("/../unins000.exe"));
#else
    // pacman keeps a folder here for each installed package.
    const QDir packages(QStringLiteral("/var/lib/pacman/local"));
    return program == QLatin1String("/usr/bin/clippie")
        && !packages.entryList({QStringLiteral("clippie-%1-*").arg(version)}, QDir::Dirs).isEmpty();
#endif
}

QString Updater::fileSuffix() {
#ifdef Q_OS_WIN
    return QStringLiteral(".exe");
#else
    return QStringLiteral("-x86_64.pkg.tar.zst");
#endif
}

void Updater::check() {
    QDir(m_options.folder).removeRecursively(); // What the last update left.
    askGitHub();
}

void Updater::askGitHub() {
    QNetworkReply *reply = m_network.get(requestFor(m_options.latestRelease));
    connect(reply, &QNetworkReply::finished, this, [this, reply] { readAnswer(reply); });
}

void Updater::readAnswer(QNetworkReply *reply) {
    reply->deleteLater();
    const bool answered = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid();
    if (!answered && !m_options.retriesMs.isEmpty()) {
        QTimer::singleShot(m_options.retriesMs.takeFirst(), this, &Updater::askGitHub);
        return;
    }
    if (reply->error() != QNetworkReply::NoError)
        return;
    const auto release = Release::fromGitHub(reply->readAll(), fileSuffix());
    if (!release || release->version <= QVersionNumber::fromString(m_options.currentVersion))
        return;
    m_release = *release;
    setState(Available);
}

void Updater::accept() {
    if (m_state != Available && m_state != Failed)
        return;
    m_percent = 0;
    m_hash.reset();
    if (!QDir().mkpath(m_options.folder) || !m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setState(Failed);
        return;
    }
    m_download = m_network.get(requestFor(m_release.file));
    connect(m_download, &QNetworkReply::readyRead, this, &Updater::saveArrived);
    connect(m_download, &QNetworkReply::finished, this, [this, reply = m_download.data()] { finishDownload(reply); });
    setState(Downloading);
}

void Updater::saveArrived() {
    const QByteArray data = m_download->readAll();
    m_hash.addData(data);
    if (m_file.write(data) != data.size() || m_file.pos() > m_release.size) {
        m_download->abort();
        return;
    }
    const int percent = int(m_file.pos() * 100 / m_release.size);
    if (percent == m_percent)
        return;
    m_percent = percent;
    emit changed();
}

void Updater::finishDownload(QNetworkReply *reply) {
    reply->deleteLater();
    const bool saved = m_file.flush();
    m_file.close();
    if (m_state != Downloading) // Stopped by the user.
        return;
    if (reply->error() != QNetworkReply::NoError || !saved || m_hash.result() != m_release.sha256)
        setState(Failed);
    else
        install();
}

void Updater::install() {
#ifdef Q_OS_WIN
    // It shows its own progress, quits this Clippie and starts the new one, so it must outlive us.
    const bool started = QProcess::startDetached(
        m_file.fileName(), {QStringLiteral("/SILENT"), QStringLiteral("/NORESTART"), QStringLiteral("/RELAUNCH=yes")});
    setState(started ? Idle : Failed);
#else
    setState(Installing);
    // Its full path, because this runs as administrator.
    m_process.start(m_options.elevate, {"/usr/bin/pacman", "-U", "--noconfirm", m_file.fileName()});
#endif
}

void Updater::decline() {
    if (m_state == Installing) // pacman cannot be stopped halfway.
        return;
    setState(Idle);
    if (m_download)
        m_download->abort();
}

void Updater::setState(State state) {
    if (m_state == state)
        return;
    m_state = state;
    emit changed();
}
