#pragma once

#include <QByteArray>
#include <QLocalSocket>
#include <QObject>
#include <QRect>
#include <QStringList>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

// Clippie's global shortcuts on Hyprland. Wayland apps cannot claim any, so
// hyprland_session.lua adds them to the running compositor and announces them
// on Hyprland's event socket. The user's config files are never touched.
class HyprlandShortcuts : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

public:
    // Tests pass a fake hyprctl and their own socket; empty means the running session.
    explicit HyprlandShortcuts(const QString &hyprctl = {}, const QString &eventSocket = {}, QObject *parent = nullptr);
    ~HyprlandShortcuts() override;

    QString problem() const { return m_problem; }
    // Clippie's shortcuts that something else already uses, as Hyprland spells them.
    static QStringList takenShortcuts(const QByteArray &bindsJson);

signals:
    void problemChanged();
    void historyRequested();
    void pasteRequested(int index);
    void dragStarted();
    void dragFinished(const QRect &area);

private:
    void readEvents();
    void handleMessage(const QByteArray &message);
    void addShortcuts();
    void setProblem(const QString &problem);

    QString m_hyprctl;
    QString m_eventSocket;
    QLocalSocket m_events;
    QTimer m_reconnect;
    QString m_problem;
    bool m_added = false;
};
