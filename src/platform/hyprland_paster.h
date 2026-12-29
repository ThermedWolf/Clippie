#pragma once

#include <QLocalSocket>
#include <QTimer>
#include <functional>

#include "hyprland_keys.h"
#include "text_paster.h"

// Pastes on Hyprland, which presses the keys: those of the text, or Ctrl+V. It names
// the modifiers of each, so the shortcut keys can still be held meanwhile.
class HyprlandPaster : public TextPaster {
    Q_OBJECT

public:
    enum class Method { None, Type, Paste, PasteInTerminal };

    // How to reach Hyprland. Tests use stand-ins.
    struct Session {
        QString hyprctl;
        QString commandSocket;
        std::function<QByteArray()> keymap;
    };
    static Session runningSession();

    explicit HyprlandPaster(ClipboardMonitor &clipboard, const Session &session = runningSession(), QObject *parent = nullptr);

    static Method methodFor(const QString &text, const QByteArray &activeWindowJson);

protected:
    void deliver(const QString &text) override;

private:
    void deliverBy(Method method, const QString &text);
    // False when a letter is not on the keyboard.
    bool type(const QString &text);
    void typeNext();
    void readReply();
    void finishTyping(bool complete);
    void pasteThroughClipboard(const QString &text, bool terminal);

    Session m_session;
    QByteArray m_window; // The address of the active one.
    QList<HyprlandKeys::Stroke> m_strokes;
    qsizetype m_typed = 0;
    QLocalSocket m_commands;
    QTimer m_nextStroke;
    QTimer m_replyLimit;
};
