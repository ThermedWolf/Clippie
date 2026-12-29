#include "firewall.h"

#include <QFile>
#include <QStandardPaths>

namespace {

// Runs as administrator, with ufw and the port. Clippie refuses other addresses itself, so
// the port only opens for those that local networks use. After a failure, the rules that
// were made stay: they do no harm, and trying again skips them.
constexpr auto AllowScript = R"(set -e
for network in 10.0.0.0/8 172.16.0.0/12 192.168.0.0/16 169.254.0.0/16; do
  "$1" allow from "$network" to any port "$2" comment clippie
done
)";

// Empty when there is no such file or it cannot be read.
QString contentOf(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

} // namespace

Firewall::Firewall(quint16 port, const QString &folder, const QString &elevate, QObject *parent)
    : QObject(parent), m_port(port), m_folder(folder), m_elevate(elevate), m_state(readState()) {
    connect(&m_process, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus status) { finish(status == QProcess::NormalExit && code == 0); });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false);
    });
}

void Firewall::ask() {
    refresh();
    if (m_state == Open)
        return;
    m_asking = true;
    emit changed();
}

void Firewall::allow() {
    if (working())
        return;
    m_failed = false;
    // Its full path, because this runs as administrator.
    const QString ufw = QStandardPaths::findExecutable(QStringLiteral("ufw"), {"/usr/bin", "/usr/sbin"});
    m_process.start(m_elevate, {"/bin/sh", "-c", AllowScript, "clippie-firewall", ufw, QString::number(m_port)});
    emit changed();
}

void Firewall::finish(bool succeeded) {
    m_failed = !succeeded;
    if (succeeded) {
        m_state = Open;
        m_asking = false;
        emit answered();
        emit opened();
    }
    emit changed();
}

void Firewall::notNow() {
    m_asking = false;
    m_failed = false;
    emit answered();
    emit changed();
}

void Firewall::refresh() {
    // Rules that cannot be read say nothing new.
    if (const State state = readState(); state != Unknown)
        m_state = state;
    emit changed();
}

Firewall::State Firewall::readState() const {
    if (!contentOf(m_folder + QStringLiteral("/ufw.conf")).split(u'\n').contains(QStringLiteral("ENABLED=yes")))
        return Open;
    const QString rules = contentOf(m_folder + QStringLiteral("/user.rules"));
    if (rules.isEmpty())
        return Unknown;
    return allows(rules, m_port) ? Open : Blocked;
}

// ufw describes each of its rules in a comment:
//   ### tuple ### allow any 47653 0.0.0.0/0 any 0.0.0.0/0 in
bool Firewall::allows(const QString &rules, quint16 port) {
    constexpr QLatin1StringView start("### tuple ### allow");
    const QString wanted = QString::number(port);
    bool tcp = false;
    bool udp = false;
    const auto lines = rules.split(u'\n');
    for (const QString &line : lines) {
        const QStringList fields = line.split(u' ', Qt::SkipEmptyParts);
        if (!line.startsWith(start) || fields.size() < 10)
            continue;
        const QString protocol = fields.at(4);
        const QString ports = fields.at(5);
        const bool incoming = !fields.mid(9).filter(QStringLiteral("in")).isEmpty() && !fields.mid(9).contains("out");
        if (!incoming || (ports != wanted && ports != QLatin1String("any")))
            continue;
        tcp |= protocol != QLatin1String("udp");
        udp |= protocol != QLatin1String("tcp");
    }
    return tcp && udp;
}
