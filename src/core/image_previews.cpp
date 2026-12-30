#include "image_previews.h"

#include "history_store.h"

QString ImagePreviews::urlOf(const QString &id) {
    return QStringLiteral("image://%1/%2").arg(QLatin1StringView(Name), id);
}

QImage ImagePreviews::requestImage(const QString &id, QSize *size, const QSize &) {
    const QImage preview = QImage::fromData(m_store.imagePreview(id), "png");
    if (size)
        *size = preview.size();
    return preview;
}
