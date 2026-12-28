#include "autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#ifdef Q_OS_WIN
#include <QSettings>
#else
#include <QSaveFile>
#include <QStandardPaths>
#endif

bool Autostart::available() const {
    return !QFile::exists(QFileInfo(m_program).absolutePath() + QStringLiteral("/CMakeCache.txt"));
}

void Autostart::setEnabled(bool enabled) {
    m_failed = enabled ? !writeEntry() : !removeEntry();
    emit enabledChanged();
}

#ifdef Q_OS_WIN
namespace {

constexpr auto RunKey = "\\Run";
constexpr auto EntryName = "Clippie";
// Where Task Manager keeps what the user turned off; an odd first byte means off.
constexpr auto ApprovedKey = "\\Explorer\\StartupApproved\\Run";

} // namespace

Autostart::Autostart(const QString &location, const QString &program, QObject *parent)
    : QObject(parent), m_entryPath(location), m_program(program.isEmpty() ? QCoreApplication::applicationFilePath() : program) {
    if (m_entryPath.isEmpty())
        m_entryPath = QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion");
}

bool Autostart::enabled() const {
    const QSettings run(m_entryPath + QLatin1String(RunKey), QSettings::NativeFormat);
    const QSettings approved(m_entryPath + QLatin1String(ApprovedKey), QSettings::NativeFormat);
    const QByteArray state = approved.value(QLatin1String(EntryName)).toByteArray();
    const bool turnedOff = !state.isEmpty() && (state.at(0) & 1);
    return run.contains(QLatin1String(EntryName)) && !turnedOff;
}

bool Autostart::writeEntry() const {
    QSettings run(m_entryPath + QLatin1String(RunKey), QSettings::NativeFormat);
    run.setValue(QLatin1String(EntryName), QString(u'"' + QDir::toNativeSeparators(m_program) + u'"'));
    run.sync();
    QSettings approved(m_entryPath + QLatin1String(ApprovedKey), QSettings::NativeFormat);
    approved.remove(QLatin1String(EntryName));
    approved.sync();
    return run.status() == QSettings::NoError && enabled();
}

bool Autostart::removeEntry() const {
    QSettings run(m_entryPath + QLatin1String(RunKey), QSettings::NativeFormat);
    run.remove(QLatin1String(EntryName));
    run.sync();
    return !enabled();
}
#else
Autostart::Autostart(const QString &location, const QString &program, QObject *parent)
    : QObject(parent), m_program(program.isEmpty() ? QCoreApplication::applicationFilePath() : program) {
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    m_entryPath = (location.isEmpty() ? config + QStringLiteral("/autostart") : location) + QStringLiteral("/clippie.desktop");
}

bool Autostart::enabled() const {
    return QFile::exists(m_entryPath);
}

QString Autostart::desktopEntry(const QString &program) {
    // Quoting rules of the desktop entry format: escape these inside quotes,
    // double the backslashes once more for the file, and "%" starts a field code.
    QString escaped;
    for (const QChar c : program) {
        if (c == u'\\')
            escaped += QStringLiteral("\\\\\\\\");
        else if (c == u'"' || c == u'`' || c == u'$')
            escaped += QStringLiteral("\\\\") + c;
        else if (c == u'%')
            escaped += QStringLiteral("%%");
        else
            escaped += c;
    }
    return QStringLiteral("[Desktop Entry]\nType=Application\nName=Clippie\nIcon=clippie\nExec=\"%1\"\nTerminal=false\n")
        .arg(escaped);
}

bool Autostart::writeEntry() const {
    if (!QDir().mkpath(QFileInfo(m_entryPath).absolutePath()))
        return false;
    QSaveFile file(m_entryPath);
    return file.open(QIODevice::WriteOnly) && file.write(desktopEntry(m_program).toUtf8()) > 0 && file.commit();
}

bool Autostart::removeEntry() const {
    return !enabled() || QFile::remove(m_entryPath);
}
#endif
