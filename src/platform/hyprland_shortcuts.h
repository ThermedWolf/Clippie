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

    QString problem() const;
    // Adds the shortcuts, or replaces them when the keys changed.
    void setKeys(const QStringList &modifiers, const QString &historyKey);
    // Which of Clippie's keys something else already uses together with `modifiers`.
    static QStringList takenKeys(const QByteArray &bindsJson, const QStringList &modifiers, const QString &historyKey);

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
    void finishAdding(const char *problem, const QStringList &taken = {});
    QString startScript(const QStringList &taken) const;

    QString m_hyprctl;
    QString m_eventSocket;
    QLocalSocket m_events;
    QTimer m_reconnect;
    QStringList m_modifiers;
    QString m_historyKey;
    // Kept in English and translated when shown, so it follows a language switch.
    const char *m_problem = nullptr;
    QStringList m_taken;
    bool m_adding = false;
    bool m_addAgain = false;
    bool m_added = false;
};
