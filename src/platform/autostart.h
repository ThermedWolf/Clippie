#pragma once

#include <QObject>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

// Starts Clippie at login: through the autostart folder on Linux, and the
// user's own Run key in the registry on Windows.
class Autostart : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    // False for a build folder, which may be cleaned up before the next login.
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool failed READ failed NOTIFY enabledChanged)

public:
    // Tests pass their own program and folder, or registry key on Windows.
    explicit Autostart(const QString &location = {}, const QString &program = {}, QObject *parent = nullptr);

    bool available() const;
    bool enabled() const;
    void setEnabled(bool enabled);
    bool failed() const { return m_failed; }

#ifndef Q_OS_WIN
    static QString desktopEntry(const QString &program);
#endif

signals:
    void enabledChanged();

private:
    bool writeEntry() const;
    bool removeEntry() const;

    QString m_entryPath; // On Windows the registry key that holds Run.
    QString m_program;
    bool m_failed = false;
};
