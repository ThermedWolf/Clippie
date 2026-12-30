#pragma once

#include <QQuickImageProvider>

class HistoryStore;

// Gives QML the small version of a saved image. It is decrypted only for a card that is
// shown, and QML must not cache it.
class ImagePreviews : public QQuickImageProvider {
public:
    static constexpr auto Name = "copies";

    // On the main thread only, as the store is.
    explicit ImagePreviews(const HistoryStore &store) : QQuickImageProvider(Image), m_store(store) {}

    static QString urlOf(const QString &id);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    const HistoryStore &m_store;
};
