#pragma once

#include <QByteArray>
#include <QLocalSocket>
#include <QObject>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

// Ctrl+Alt+V on Hyprland. Wayland apps cannot claim global shortcuts, so the
// binding is added to the running compositor and announces itself on Hyprland's
// event socket. The user's config files are never touched.
class HyprlandShortcuts : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

public:
    enum class Owner { Nobody, Clippie, SomeoneElse };

    // Tests pass a fake hyprctl and their own socket; empty means the running session.
    explicit HyprlandShortcuts(const QString &hyprctl = {}, const QString &eventSocket = {}, QObject *parent = nullptr);
    ~HyprlandShortcuts() override;

    QString problem() const { return m_problem; }
    static Owner historyShortcutOwner(const QByteArray &bindsJson);

signals:
    void problemChanged();
    void historyRequested();

private:
    void readEvents();
    void checkBinding();
    void addBinding();
    void setProblem(const QString &problem);

    QString m_hyprctl;
    QString m_eventSocket;
    QLocalSocket m_events;
    QTimer m_reconnect;
    QString m_problem;
    bool m_bound = false;
};
