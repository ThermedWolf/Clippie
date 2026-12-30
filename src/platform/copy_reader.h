#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <optional>

#include "clip_image.h"

class QMimeData;

// What an app offers on the clipboard. Any app can put anything there, so whoever reads
// it says how much it wants, and nothing is read that Clippie has no use for.
class CopySource {
public:
    struct Piece {
        enum End { Complete, TooLarge, Failed };
        QByteArray data;
        End end = Failed;
    };

    virtual ~CopySource() = default;
    virtual QStringList formats() = 0;
    // Stops as soon as there is more than `limit`.
    virtual Piece read(const QString &format, qsizetype limit) = 0;
};

// A clipboard whose content is in memory already.
class MimeDataSource : public CopySource {
public:
    explicit MimeDataSource(const QMimeData *data) : m_data(data) {}
    QStringList formats() override;
    Piece read(const QString &format, qsizetype limit) override;

private:
    const QMimeData *m_data;
};

struct FoundCopy {
    std::optional<QString> text;
    std::optional<ClipImage> image;
    // There was an image, but too large or damaged.
    bool refusedImage = false;
    bool isPrivate = false;
    // Clippie placed it itself, and said so.
    bool isOurs = false;
    // The app offers nothing at all.
    bool isEmpty = false;
};

namespace CopyReader {

struct Wants {
    // Copies marked as private are not even read otherwise.
    bool privateText = false;
    bool image = false;
};

constexpr qsizetype MaxTextLength = 1024 * 1024;

// Set by KeePassXC, Bitwarden, 1Password and others on copied passwords.
constexpr auto PasswordHintFormat = "x-kde-passwordManagerHint";
// The same on Windows, where private browser windows set them too.
constexpr auto ExcludedFormat = "application/x-qt-windows-mime;value=\"ExcludeClipboardContentFromMonitorProcessing\"";
constexpr auto HistoryAllowedFormat = "application/x-qt-windows-mime;value=\"CanIncludeInClipboardHistory\"";
constexpr auto OursFormat = "application/x-clippie";
constexpr auto ImageFormat = "image/png";

// The text worth keeping, or else the image. Blank and oversized text counts as none.
// Decodes images, so not for the main thread when it wants those.
FoundCopy read(CopySource &source, const Wants &wants);

} // namespace CopyReader
