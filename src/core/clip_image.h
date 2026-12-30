#pragma once

#include <QByteArray>
#include <QSize>
#include <optional>

// A copied image that was checked: a PNG that can be decoded, with a small version of
// it for the bar. Only PNG, because every app offers that, and each other format would
// be one more decoder that a hostile app can attack.
struct ClipImage {
    static constexpr qsizetype MaxBytes = 25 * 1024 * 1024;
    // A small file can hold an image that takes gigabytes once it is decoded.
    static constexpr qint64 MaxPixels = 50'000'000;
    // Sharp on a card at twice the usual scale.
    static constexpr QSize PreviewBox{480, 240};

    QByteArray png;
    QByteArray preview;
    QSize size;

    // Nothing when it is too large, damaged or no PNG. Decodes it, so not on the main thread.
    static std::optional<ClipImage> check(const QByteArray &copied);
    static bool fits(const QSize &size);
};
