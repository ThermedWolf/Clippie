#include "autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

Autostart::Autostart(const QString &folder, const QString &program, QObject *parent)
    : QObject(parent), m_program(program.isEmpty() ? QCoreApplication::applicationFilePath() : program) {
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    m_entryPath = (folder.isEmpty() ? config + QStringLiteral("/autostart") : folder) + QStringLiteral("/clippie.desktop");
}

bool Autostart::available() const {
#ifdef Q_OS_LINUX
    return !QFile::exists(QFileInfo(m_program).absolutePath() + QStringLiteral("/CMakeCache.txt"));
#else
    // ponytail: Windows gets its Run key with the Windows phase.
    return false;
#endif
}

bool Autostart::enabled() const {
    return QFile::exists(m_entryPath);
}

void Autostart::setEnabled(bool enabled) {
    m_failed = enabled ? !writeEntry() : this->enabled() && !QFile::remove(m_entryPath);
    emit enabledChanged();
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
