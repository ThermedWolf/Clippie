#include "qt_clipboard.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QImage>
#include <QMimeData>
#include <QPointer>
#include <QThreadPool>

#include "system_clipboard.h"
#ifdef Q_OS_WIN
#include "windows_clipboard.h"
#endif

namespace {

#ifdef Q_OS_WIN
QByteArray pngOf(const QImage &image) {
    QByteArray png;
    QBuffer file(&png);
    file.open(QIODevice::WriteOnly);
    return image.save(&file, "png") ? png : QByteArray();
}
#endif

FoundCopy copyOf(const std::optional<ClipImage> &image) {
    FoundCopy copy;
    copy.image = image;
    copy.refusedImage = !image;
    return copy;
}

} // namespace

QtClipboard::QtClipboard(QObject *parent) : ClipboardReader(parent) {
    auto *clipboard = systemClipboard();
    connect(clipboard, &std::remove_pointer_t<decltype(clipboard)>::changed, this, &ClipboardReader::changed);
}

void QtClipboard::read(QClipboard::Mode mode, const CopyReader::Wants &wants) {
    ++m_request;
    const QMimeData *data = systemClipboard()->mimeData(mode);
    MimeDataSource source(data);
    const FoundCopy copy = CopyReader::read(source, {.privateText = wants.privateText, .image = false});
    const bool mayHaveImage = wants.image && !copy.text && !copy.isPrivate && !copy.isOurs && !copy.isEmpty && !data->hasUrls();
    if (mayHaveImage && data->hasFormat(QLatin1StringView(CopyReader::ImageFormat))) {
        checkImage(mode, [png = data->data(QLatin1StringView(CopyReader::ImageFormat))] { return png; });
        return;
    }
#ifdef Q_OS_WIN
    // Windows has images as pixels, and Qt gives them as such.
    if (mayHaveImage && data->hasImage()) {
        if (!WindowsClipboard::imageFits()) {
            emit found(mode, copyOf(std::nullopt));
            return;
        }
        checkImage(mode, [image = qvariant_cast<QImage>(data->imageData())] { return pngOf(image); });
        return;
    }
#endif
    emit found(mode, copy);
}

void QtClipboard::checkImage(QClipboard::Mode mode, const std::function<QByteArray()> &png) {
    QThreadPool::globalInstance()->start([guard = QPointer(this), app = QCoreApplication::instance(), mode, png, request = m_request] {
        const std::optional<ClipImage> image = ClipImage::check(png());
        // Through the app: this reader may be gone by now.
        QMetaObject::invokeMethod(app, [guard, mode, image, request] {
            if (guard && guard->m_request == request)
                emit guard->found(mode, copyOf(image));
        });
    });
}
