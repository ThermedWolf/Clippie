#include "clip_image.h"

#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QtEndian>

namespace {
const QByteArray Png = QByteArrayLiteral("png");
const QByteArray Signature = QByteArrayLiteral("\x89PNG\r\n\x1a\n");
// Each part of a PNG has its length and its name in front, and a checksum behind it.
constexpr qsizetype LengthBytes = 4;
constexpr qsizetype NameBytes = 4;
constexpr qsizetype ChecksumBytes = 4;

// A PNG can hold any number of compressed notes. The decoder unpacks them all, so a small
// file could fill the memory, whatever the size of its image.
std::optional<QByteArray> withoutNotes(const QByteArray &png) {
    if (!png.startsWith(Signature))
        return std::nullopt;
    QByteArray kept = Signature;
    kept.reserve(png.size());
    for (qsizetype at = Signature.size(); png.size() - at >= LengthBytes + NameBytes + ChecksumBytes;) {
        const qsizetype length = LengthBytes + NameBytes + qsizetype(qFromBigEndian<quint32>(png.constData() + at)) + ChecksumBytes;
        if (length > png.size() - at)
            return std::nullopt;
        const QByteArrayView part = QByteArrayView(png).sliced(at, length);
        const QByteArrayView name = part.sliced(LengthBytes, NameBytes);
        if (name != "tEXt" && name != "zTXt" && name != "iTXt")
            kept.append(part);
        if (name == "IEND")
            return kept;
        at += length;
    }
    return std::nullopt;
}
} // namespace

bool ClipImage::fits(const QSize &size) {
    return !size.isEmpty() && qint64(size.width()) * size.height() <= MaxPixels;
}

std::optional<ClipImage> ClipImage::check(const QByteArray &copied) {
    if (copied.size() > MaxBytes)
        return std::nullopt;
    const std::optional<QByteArray> png = withoutNotes(copied);
    if (!png)
        return std::nullopt;
    QBuffer file;
    file.setData(*png);
    file.open(QIODevice::ReadOnly);
    // Never another decoder than that of PNG, whatever the data looks like.
    QImageReader reader(&file, Png);
    reader.setAutoDetectImageFormat(false);
    // This reads only the start of the file.
    if (!fits(reader.size()))
        return std::nullopt;
    const QImage image = reader.read();
    if (image.isNull())
        return std::nullopt;

    // A line of one pixel high stays one pixel high.
    const QSize small = image.size().scaled(PreviewBox, Qt::KeepAspectRatio).expandedTo({1, 1}).boundedTo(image.size());
    ClipImage checked{.png = *png, .preview = {}, .size = image.size()};
    QBuffer preview(&checked.preview);
    preview.open(QIODevice::WriteOnly);
    if (!image.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(&preview, Png.constData()))
        return std::nullopt;
    return checked;
}
