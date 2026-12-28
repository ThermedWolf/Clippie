#pragma once

#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QString>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

class ClipboardMonitor;

// Puts a saved copy into the app the user is working in. Short single lines are
// typed letter by letter; everything else is a normal paste, because a typed
// line break acts as Enter: it would send a chat message or run a command.
class TextPaster : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

public:
    enum class Method { None, Type, Paste, PasteInTerminal };

    static constexpr int MaxTypedLength = 120;

    // Tests pass fake executables; empty means the running session's.
    explicit TextPaster(ClipboardMonitor &clipboard, const QString &hyprctl = {}, const QString &wtype = {},
                        QObject *parent = nullptr);
    ~TextPaster() override;

    bool busy() const { return m_busy; }
    QString problem() const { return m_problem ? tr(m_problem) : QString(); }
    // Without the animation, short text is pasted at once as well.
    void setTypingAnimated(bool animated) { m_typingAnimated = animated; }
    void paste(const QString &text);

    static Method methodFor(const QString &text, const QByteArray &activeWindowJson);
    // Milliseconds between letters; long texts go faster so none takes over a second.
    static int typingDelay(qsizetype length);

signals:
    void busyChanged();
    void problemChanged();

private:
    void startNext();
    void deliver(const QString &text, Method method);
    void type(const QString &text);
    void pasteThroughClipboard(const QString &text, bool terminal);
    void finish(const char *problem = nullptr);

    ClipboardMonitor &m_clipboard;
    QString m_hyprctl;
    QString m_wtype;
    QQueue<QString> m_queue;
    QProcess m_typing;
    QTimer m_typingLimit;
    // Kept in English and translated when shown, so it follows a language switch.
    const char *m_problem = nullptr;
    bool m_typingAnimated = true;
    bool m_busy = false;
};
