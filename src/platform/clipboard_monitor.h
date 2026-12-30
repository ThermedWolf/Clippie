#pragma once

#include <QDeadlineTimer>
#include <QList>
#include <QObject>
#include <QRect>
#include <QString>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>
#include <memory>
#include <optional>

#include "clipboard_reader.h"

// Reports text, images and files copied in any app, and puts them back on the clipboard.
class ClipboardMonitor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)

public:
    static constexpr qsizetype MaxTextLength = CopyReader::MaxTextLength;
    static constexpr int PrivateTextMs = 30000;
    // How long what was placed here is not taken for a new copy.
    static constexpr int PlacedTextMs = 5000;

    // Tests use shorter times.
    explicit ClipboardMonitor(QObject *parent = nullptr, int privateTextMs = PrivateTextMs, int placedTextMs = PlacedTextMs);
    ~ClipboardMonitor() override;

    bool paused() const { return m_paused; }
    void setPaused(bool paused);
    void setText(const QString &text);
    // For pasting and for copies from other devices, which are in the history already.
    void setTextWithoutSaving(const QString &text);
    // The same for an image.
    void setImage(const QByteArray &png);
    void setFiles(const ClipFiles &files);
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

    // Whether `text` is what was placed, apart from the line breaks Windows changes.
    static bool isSameText(QString placed, QString text);

signals:
    void pausedChanged();
    void textCopied(const QString &text);
    void imageCopied(const ClipImage &image);
    void filesCopied(const ClipFiles &files);
    // An image was copied, but it is too large or damaged.
    void imageRefused();
    // Never to be written to disk.
    void privateTextCopied(const QString &text);
    // `area` is where on the desktop the user dragged.
    void selectionCopied(const QString &text, const QRect &area);
    // The user did select something by dragging, but the app offers nothing. GTK 4.24 loses
    // every second change of its selection on GNOME.
    void selectionVanished();

private:
    // One of these. Files also have their paths as text.
    struct Placed {
        QString text = {};
        QByteArray image = {};
        QStringList files = {};
        QDeadlineTimer limit = {};
    };

    void place(const QString &text);
    void rememberPlaced(Placed placed);
    bool wasJustPlaced(const FoundCopy &copy) const;
    void readClipboard();
    void copyFound(const FoundCopy &copy);
    void newTextFound(const QString &text);
    void selectionFound(const FoundCopy &copy);
    void copySelection();
    void privateTextFound(const std::optional<QString> &text);
    void stopForgetting();

    std::unique_ptr<ClipboardReader> m_reader;
    bool m_paused = false;
    int m_placedTextMs;
    // More than one, since copies can arrive right after each other.
    QList<Placed> m_placed;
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
