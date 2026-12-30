#include "qt_clipboard.h"

#include <QCoreApplication>
#include <QMimeData>
#include <QPointer>
#include <QThreadPool>

#include "system_clipboard.h"
#ifdef Q_OS_WIN
#include "windows_clipboard.h"
#endif

namespace {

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
#ifdef Q_OS_WIN
    if (const auto image = mayHaveImage ? WindowsClipboard::image() : std::nullopt) {
        const auto check = image->format == WindowsClipboard::CopiedImage::Png ? &ClipImage::check : &ClipImage::checkDib;
        checkImage(mode, [check, copied = image->data] { return check(copied); });
        return;
    }
#else
    if (mayHaveImage && data->hasFormat(QLatin1StringView(CopyReader::ImageFormat))) {
        checkImage(mode, [png = data->data(QLatin1StringView(CopyReader::ImageFormat))] { return ClipImage::check(png); });
        return;
    }
#endif
    emit found(mode, copy);
}

void QtClipboard::checkImage(QClipboard::Mode mode, const Check &check) {
    QThreadPool::globalInstance()->start([guard = QPointer(this), app = QCoreApplication::instance(), mode, check, request = m_request] {
        const std::optional<ClipImage> image = check();
        // Through the app: this reader may be gone by now.
        QMetaObject::invokeMethod(app, [guard, mode, image, request] {
            if (guard && guard->m_request == request)
                emit guard->found(mode, copyOf(image));
        });
    });
}
