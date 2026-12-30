#pragma once

#include <QBuffer>
#include <QImage>
#include <QRandomGenerator>

// Images to copy in the tests.
namespace Pictures {

inline QByteArray fileOf(const QImage &image, const char *format = "png") {
    QByteArray data;
    QBuffer file(&data);
    file.open(QIODevice::WriteOnly);
    image.save(&file, format);
    return data;
}

inline QByteArray plain(int width, int height, Qt::GlobalColor color = Qt::red) {
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(color);
    return fileOf(image);
}

// Hardly gets smaller as a PNG: about 3 bytes for each pixel.
inline QByteArray noise(int width, int height, quint32 seed) {
    QImage image(width, height, QImage::Format_RGB32);
    QRandomGenerator random(seed);
    random.fillRange(reinterpret_cast<quint32 *>(image.bits()), image.sizeInBytes() / 4);
    return fileOf(image);
}

} // namespace Pictures
