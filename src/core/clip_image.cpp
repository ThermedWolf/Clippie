#include "clip_image.h"

#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QtEndian>
#include <cstdlib>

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

// Decodes with this one decoder, whatever the data looks like. Reading the size takes only
// the start of the file.
QImage decode(const QByteArray &data, const QByteArray &format) {
    QBuffer file;
    file.setData(data);
    file.open(QIODevice::ReadOnly);
    QImageReader reader(&file, format);
    reader.setAutoDetectImageFormat(false);
    // The height of a BMP is negative when its rows go from top to bottom.
    const QSize size = reader.size();
    return ClipImage::fits({size.width(), std::abs(size.height())}) ? reader.read() : QImage();
}

template <typename T>
T fieldOf(const QByteArray &data, qsizetype at) {
    return qFromLittleEndian<T>(data.constData() + at);
}

// Where the pixels start, or nothing when it is no plain image or does not hold all of them.
std::optional<quint32> pixelsOf(const QByteArray &dib) {
    constexpr quint32 ShortHeader = 40, LongestHeader = 124;
    constexpr quint32 Plain = 0, WithMasks = 3;
    if (dib.size() < ShortHeader || dib.size() > ClipImage::MaxDibBytes)
        return std::nullopt;
    const quint32 header = fieldOf<quint32>(dib, 0);
    const qint64 width = fieldOf<qint32>(dib, 4);
    const qint64 height = std::abs(qint64(fieldOf<qint32>(dib, 8))); // Negative from top to bottom.
    const int bits = fieldOf<quint16>(dib, 14);
    const quint32 kind = fieldOf<quint32>(dib, 16);
    const quint32 colors = fieldOf<quint32>(dib, 32);
    const bool isKnown = header >= ShortHeader && header <= LongestHeader && (kind == Plain || kind == WithMasks)
        && QList{1, 4, 8, 16, 24, 32}.contains(bits) && colors <= 256;
    if (!isKnown || width <= 0 || height <= 0 || width * height > ClipImage::MaxPixels)
        return std::nullopt;
    const quint32 masks = header == ShortHeader && kind == WithMasks ? 12 : 0;
    const quint32 palette = (colors == 0 && bits <= 8 ? 1u << bits : colors) * 4;
    const quint32 start = header + masks + palette;
    const qint64 row = (width * bits + 31) / 32 * 4;
    return dib.size() >= start + row * height ? std::optional(start) : std::nullopt;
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
    const QImage image = decode(*png, Png);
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

std::optional<ClipImage> ClipImage::checkDib(const QByteArray &dib) {
    const std::optional<quint32> pixels = pixelsOf(dib);
    if (!pixels)
        return std::nullopt;
    constexpr quint32 FileHeader = 14;
    QByteArray bmp("BM", 2);
    for (const quint32 field : {quint32(dib.size()) + FileHeader, 0u, *pixels + FileHeader}) {
        const quint32 stored = qToLittleEndian(field);
        bmp.append(reinterpret_cast<const char *>(&stored), sizeof stored);
    }
    const QImage image = decode(bmp + dib, "bmp");
    QByteArray png;
    QBuffer file(&png);
    file.open(QIODevice::WriteOnly);
    if (image.isNull() || !image.save(&file, Png.constData()))
        return std::nullopt;
    return check(png);
}
