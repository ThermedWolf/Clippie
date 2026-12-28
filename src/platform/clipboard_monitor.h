#pragma once

#include <QMimeData>
#include <QObject>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>
#include <optional>

// Reports text copied in any app, and puts a text back on the clipboard.
class ClipboardMonitor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)

public:
    static constexpr qsizetype MaxTextLength = 1024 * 1024;

    explicit ClipboardMonitor(QObject *parent = nullptr);

    bool paused() const { return m_paused; }
    void setPaused(bool paused);
    void setText(const QString &text);

    // The text worth keeping, or nothing for blank, oversized, non-text and
    // password-manager copies.
    static std::optional<QString> textToKeep(const QMimeData *data);

signals:
    void pausedChanged();
    void textCopied(const QString &text);

private:
    void readClipboard();

    bool m_paused = false;
};
