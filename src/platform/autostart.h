#pragma once

#include <QObject>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

// Starts Clippie at login through the desktop's own autostart folder.
class Autostart : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    // False for a build folder, which may be cleaned up before the next login.
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool failed READ failed NOTIFY enabledChanged)

public:
    // Tests pass their own folder and program.
    explicit Autostart(const QString &folder = {}, const QString &program = {}, QObject *parent = nullptr);

    bool available() const;
    bool enabled() const;
    void setEnabled(bool enabled);
    bool failed() const { return m_failed; }

    static QString desktopEntry(const QString &program);

signals:
    void enabledChanged();

private:
    bool writeEntry() const;

    QString m_entryPath;
    QString m_program;
    bool m_failed = false;
};
