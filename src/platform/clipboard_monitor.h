#pragma once

#include <QMimeData>
#include <QObject>
#include <QRect>
#include <QString>
#include <QTimer>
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
    // For pasting: the text is already in the history and keeps its place there.
    void setTextWithoutSaving(const QString &text);

    // Copies what the user selects between these two calls. On Linux, apps
    // publish their selection by themselves, so no keys are sent. Windows has no
    // such thing, so there the app is told to copy.
    void beginSelection();
    void finishSelection(const QRect &area);

    // The text worth keeping, or nothing for blank, oversized, non-text and
    // password-manager copies.
    static std::optional<QString> textToKeep(const QMimeData *data);
    // Whether `text` is what was placed, apart from the line breaks Windows changes.
    static bool isSameText(QString placed, QString text);

signals:
    void pausedChanged();
    void textCopied(const QString &text);
    // `area` is where on the desktop the user dragged.
    void selectionCopied(const QString &text, const QRect &area);

private:
    void readClipboard();
    void copySelection();

    bool m_paused = false;
    std::optional<QString> m_textNotToSave;
    bool m_selectionChanged = false;
    QRect m_selectionArea;
    QTimer m_selectionSettle;
    // Runs while an app that was told to copy may still do so.
    QTimer m_copyRequested;
};
