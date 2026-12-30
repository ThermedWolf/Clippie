#pragma once

#include <QByteArray>
#include <QLocalSocket>
#include <QStringList>
#include <QTimer>
#include <optional>

#include "shortcuts.h"

// Clippie's global shortcuts on Hyprland. Wayland apps cannot claim any, so
// hyprland_session.lua adds them to the running compositor and announces them
// on Hyprland's event socket. The user's config files are never touched.
class HyprlandShortcuts : public Shortcuts {
    Q_OBJECT

public:
    // Tests pass a fake hyprctl and their own socket; empty means the running session.
    explicit HyprlandShortcuts(const QString &hyprctl = {}, const QString &eventSocket = {}, QObject *parent = nullptr);
    ~HyprlandShortcuts() override;

    // Which of Clippie's keys something else already uses together with `modifiers`.
    // `openingKeys` open the bar and the history. The arrow keys are also used on their
    // own, and then listed as "plain Left". The digits are also used with `shareModifiers`,
    // and then listed by their shareName().
    static QStringList takenKeys(const QByteArray &bindsJson, const QStringList &modifiers, const QStringList &openingKeys,
                                 const QStringList &shareModifiers = {});

protected:
    void applyKeys() override;
    void applyArrows() override;

private:
    void readEvents();
    void handleMessage(const QByteArray &message);
    void addShortcuts();
    void finishRun();
    void finishAdding(bool added, const QStringList &taken);
    QString startScript(const QStringList &taken) const;

    QString m_hyprctl;
    QString m_eventSocket;
    QLocalSocket m_events;
    QTimer m_reconnect;
    bool m_adding = false; // Or switching the arrow keys: one call at a time.
    bool m_addAgain = false;
    bool m_added = false;
    // What the script in Hyprland was last told, or nothing when that is unsure.
    std::optional<Qt::Edges> m_arrowsCaught = Qt::Edges();
};
