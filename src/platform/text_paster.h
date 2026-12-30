#pragma once

#include <QObject>
#include <QQueue>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

class ClipboardMonitor;

// Puts a saved copy into the app the user is working in, one at a time. Short
// single lines are typed letter by letter; everything else is a normal paste,
// because a typed line break acts as Enter: it would send a chat message or run
// a command. Each desktop has its own subclass that does the actual work.
class TextPaster : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

public:
    static constexpr int MaxTypedLength = 120;

    explicit TextPaster(ClipboardMonitor &clipboard, QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    QString problem() const { return m_problem ? tr(m_problem) : QString(); }
    // Without the animation, short text is pasted at once as well.
    void setTypingAnimated(bool animated) { m_typingAnimated = animated; }
    void paste(const QString &text);
    // Never typed, and marked as private on the clipboard, which it leaves by itself.
    void pastePrivate(const QString &text);
    void pasteImage(const QByteArray &png);

    static bool isOneShortLine(const QString &text);
    // Milliseconds between letters; long texts go faster so none takes over a second.
    static int typingDelay(qsizetype length);

signals:
    void busyChanged();
    void problemChanged();

protected:
    // Calls finish() once `text` has arrived or cannot. For an image it is empty, and
    // placeOnClipboard() places the image.
    virtual void deliver(const QString &text) = 0;
    // `problem` is English text marked with QT_TR_NOOP, or null when it worked.
    void finish(const char *problem = nullptr);

    void placeOnClipboard(const QString &text);
    bool typingAnimated() const { return m_typingAnimated && !m_current.isPrivate && m_current.image.isEmpty(); }

private:
    struct Paste {
        QString text;
        bool isPrivate = false;
        QByteArray image = {};
    };
    void enqueue(const Paste &paste);
    void startNext();

    ClipboardMonitor &m_clipboard;
    QQueue<Paste> m_queue;
    Paste m_current;
    // Kept in English and translated when shown, so it follows a language switch.
    const char *m_problem = nullptr;
    bool m_typingAnimated = true;
    bool m_busy = false;
};
