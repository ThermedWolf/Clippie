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
    static constexpr int PrivateTextMs = 30000;

    // Tests let private texts disappear sooner.
    explicit ClipboardMonitor(QObject *parent = nullptr, int privateTextMs = PrivateTextMs);
    ~ClipboardMonitor() override;

    bool paused() const { return m_paused; }
    void setPaused(bool paused);
    void setText(const QString &text);
    // For pasting: the text is already in the history and keeps its place there.
    void setTextWithoutSaving(const QString &text);
    // A password from another device or from the history. It stays marked as private, and
    // leaves the clipboard by itself, since no password manager clears it.
    void setPrivateText(const QString &text);
    // Copies marked as private are not even read unless this is on.
    void setReportsPrivate(bool reports) { m_reportsPrivate = reports; }

    // Copies what the user selects between these two calls. On Linux, apps
    // publish their selection by themselves, so no keys are sent. Windows has no
    // such thing, so there the app is told to copy.
    void beginSelection();
    // When `keysHeld` is false, nobody asked for this copy, so it is made only
    // where the copy keys can do no harm.
    void finishSelection(const QRect &area, bool keysHeld = true);

    // After selectionVanished(), when the app is told to copy: that copy is the dragged one.
    void expectCopyByApp();

    // The text worth keeping, or nothing for blank, oversized, non-text and
    // password-manager copies.
    static std::optional<QString> textToKeep(const QMimeData *data);
    // Whether `text` is what was placed, apart from the line breaks Windows changes.
    static bool isSameText(QString placed, QString text);

signals:
    void pausedChanged();
    void textCopied(const QString &text);
    // Never to be written to disk.
    void privateTextCopied(const QString &text);
    // `area` is where on the desktop the user dragged.
    void selectionCopied(const QString &text, const QRect &area);
    // The user did select something by dragging, but the app offers nothing. GTK 4.24 loses
    // every second change of its selection on GNOME.
    void selectionVanished();

private:
    void readClipboard();
    void copySelection();
    void privateTextFound(const QMimeData &data);
    void stopForgetting();

    bool m_paused = false;
    std::optional<QString> m_textNotToSave;
    bool m_reportsPrivate = false;
    // The private text placed here, for as long as it may stay.
    QString m_privateText;
    QTimer m_forgetPrivate;
    bool m_selectionChanged = false;
    QRect m_selectionArea;
    bool m_selectionAsked = true;
    QTimer m_selectionSettle;
    // Runs while an app that was told to copy may still do so.
    QTimer m_copyRequested;
};
