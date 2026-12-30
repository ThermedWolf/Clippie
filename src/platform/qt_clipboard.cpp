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
#ifdef Q_OS_WIN
    constexpr bool ReadsFiles = false; // WindowsClipboard does.
#else
    constexpr bool ReadsFiles = true;
#endif
    const FoundCopy copy = CopyReader::read(source, {.privateText = wants.privateText, .image = false, .files = wants.files && ReadsFiles});
    if (copy.files) {
        reportFiles(mode, *copy.files);
        return;
    }
    const bool mayHaveOther = !copy.isPrivate && !copy.isOurs && !copy.isEmpty;
    const bool mayHaveImage = wants.image && mayHaveOther && !copy.text && !data->hasUrls();
#ifdef Q_OS_WIN
    if (const auto files = wants.files && mayHaveOther ? WindowsClipboard::files() : std::nullopt) {
        if (files->areCut)
            emit found(mode, {});
        else
            reportFiles(mode, files->files);
        return;
    }
    if (const auto image = mayHaveImage ? WindowsClipboard::image() : std::nullopt) {
        const auto check = image->format == WindowsClipboard::CopiedImage::Png ? &ClipImage::check : &ClipImage::checkDib;
        report(mode, [check, copied = image->data] { return copyOf(check(copied)); });
        return;
    }
#else
    if (mayHaveImage && data->hasFormat(QLatin1StringView(CopyReader::ImageFormat))) {
        report(mode, [png = data->data(QLatin1StringView(CopyReader::ImageFormat))] { return copyOf(ClipImage::check(png)); });
        return;
    }
#endif
    emit found(mode, copy);
}

void QtClipboard::reportFiles(QClipboard::Mode mode, const ClipFiles &files) {
    FoundCopy copy;
    copy.files = files;
    report(mode, [copy]() mutable {
        copy.measure();
        return copy;
    });
}

void QtClipboard::report(QClipboard::Mode mode, const Check &check) {
    QThreadPool::globalInstance()->start([guard = QPointer(this), app = QCoreApplication::instance(), mode, check, request = m_request] {
        const FoundCopy copy = check();
        // Through the app: this reader may be gone by now.
        QMetaObject::invokeMethod(app, [guard, mode, copy, request] {
            if (guard && guard->m_request == request)
                emit guard->found(mode, copy);
        });
    });
}
