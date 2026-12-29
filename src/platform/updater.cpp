#include "updater.h"

#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <algorithm>
#include <chrono>

namespace {

using namespace std::chrono_literals;

QNetworkRequest requestFor(const QUrl &url) {
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Clippie"));
    request.setTransferTimeout(30s); // Without any data arriving.
    return request;
}

#ifndef Q_OS_WIN
// Runs as administrator, with the package, its SHA-256 and the command that installs it. Any program of the user can
// change the download while the password is asked. So this takes a copy that only the
// administrator can reach, and installs that if it is still the file GitHub has.
constexpr auto InstallScript = R"(set -e
folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT
package=$folder/$(basename "$1")
cp -- "$1" "$package"
echo "$2  $package" | sha256sum --check --status
shift 2
"$@" "$package"
)";
#endif

} // namespace

Updater::Updater(const Options &options, QObject *parent)
    : QObject(parent), m_options(options), m_file(options.folder + QStringLiteral("/clippie-update") + fileSuffix(options.debian)) {
    connect(&m_plan, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (status != QProcess::NormalExit || code != 0 || upgradesOthers(m_plan.readAllStandardOutput()))
            setState(SystemTooOld);
        else
            installChecked();
    });
    connect(&m_plan, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            setState(Failed);
    });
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
    m_plan.disconnect(this);
    // The user is quitting. An update that ends now must not start Clippie again.
    m_process.disconnect(this);
}

bool Updater::canInstall(const QString &program, const QString &version) {
#ifdef Q_OS_WIN
    Q_UNUSED(version)
    return QFile::exists(QFileInfo(program).absolutePath() + QStringLiteral("/../unins000.exe"));
#else
    if (program == QLatin1String("/usr/bin/clippie") && QFile::exists(QStringLiteral("/var/lib/dpkg/info/clippie.list")))
        return true;
    // pacman keeps a folder here for each installed package.
    const QDir packages(QStringLiteral("/var/lib/pacman/local"));
    return program == QLatin1String("/usr/bin/clippie")
        && !packages.entryList({QStringLiteral("clippie-%1-*").arg(version)}, QDir::Dirs).isEmpty();
#endif
}

bool Updater::usesDebianPackages() {
    return QFile::exists(QStringLiteral("/var/lib/dpkg/status")) && !QFile::exists(QStringLiteral("/var/lib/pacman/local"));
}

QString Updater::fileSuffix(bool debian) {
#ifdef Q_OS_WIN
    Q_UNUSED(debian)
    return QStringLiteral(".exe");
#else
    return debian ? QStringLiteral("_amd64.deb") : QStringLiteral("-x86_64.pkg.tar.zst");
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
    const auto release = Release::fromGitHub(reply->readAll(), fileSuffix(m_options.debian));
    if (!release || release->version <= QVersionNumber::fromString(m_options.currentVersion))
        return;
    m_release = *release;
    setState(Available);
}

void Updater::accept() {
    if (m_state != Available && m_state != Failed && m_state != SystemTooOld)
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
    if (m_options.debian)
        m_plan.start(m_options.aptGet, {"--simulate", "install", QFileInfo(m_file).absoluteFilePath()});
    else
        m_plan.start(m_options.pacman, {"-U", "--print", "--print-format", "%n", m_file.fileName()});
#endif
}

void Updater::installChecked() {
#ifndef Q_OS_WIN
    QStringList arguments{"/bin/sh", "-c", InstallScript, "clippie-update", m_file.fileName(), QString::fromLatin1(m_release.sha256.toHex())};
    if (m_options.debian) // Ubuntu may be installing its own updates at that moment.
        arguments << m_options.aptGet << "install" << "--yes" << "--no-remove" << "-o" << "DPkg::Lock::Timeout=120";
    else
        arguments << m_options.pacman << "-U" << "--noconfirm";
    m_process.start(m_options.elevate, arguments);
#endif
}

// They would also bring newer versions of the packages that Clippie needs. Upgrading Qt or
// glibc without the rest can break the desktop, so that is left to a full update of the system.
bool Updater::upgradesOthers(const QByteArray &plan) const {
    if (m_options.debian) {
        // apt prints "Inst name [old version] (new version)" for an upgrade, and "Remv name".
        static const QRegularExpression changed(QStringLiteral("^(Remv |Inst (?!clippie )\\S+ \\[)"), QRegularExpression::MultilineOption);
        return changed.match(QString::fromUtf8(plan)).hasMatch();
    }
    const QStringList installed = QDir(m_options.packages).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    const QStringList planned = QString::fromUtf8(plan).split(u'\n', Qt::SkipEmptyParts);
    return std::ranges::any_of(planned, [&](const QString &name) {
        // The folders are called name-version-release.
        const QRegularExpression folder(QStringLiteral("\\A%1-[^-]+-[^-]+\\z").arg(QRegularExpression::escape(name)));
        return name != QLatin1String("clippie") && !installed.filter(folder).isEmpty();
    });
}

void Updater::decline() {
    if (m_state == Installing) // That cannot be stopped halfway.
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
