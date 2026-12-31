#pragma once

#include <QByteArray>
#include <QCborMap>
#include <QObject>
#include <functional>
#include <memory>
#include <optional>

#include "clip_files.h"
#include "clip_image.h"

class ArrivingFiles;
class ReceivedFiles;

// Receives images and files from one device. It agrees on the size first, asks for each
// part, and never takes more than that.
class LargeCopyReceiver : public QObject {
    Q_OBJECT

public:
    using Send = std::function<void(const QCborMap &)>;
    LargeCopyReceiver(ReceivedFiles &store, const Send &send, QObject *parent = nullptr);
    ~LargeCopyReceiver() override;

    // `mayTake` is false while this device takes no copies.
    void announced(const QCborMap &message, bool mayTake, bool isFromFriend);
    // False when the other side breaks the agreement.
    bool partArrived(const QCborMap &message);
    void stopped(const QCborMap &message);
    // Images that are still being checked stay: they are complete, and will not be sent again.
    void connectionLost();
    // Also those images.
    void forget();
    // Something newer was copied, so what arrives now must not replace it.
    void overtake();

signals:
    // `late` copies only belong in the history.
    void imageArrived(const ClipImage &image, bool late);
    void filesArrived(const ClipFiles &files, bool late);

private:
    struct Arriving {
        qint64 sequence = 0;
        qint64 left = 0;
        // One of these.
        QByteArray image;
        std::unique_ptr<ArrivingFiles> files;
    };

    struct Check {
        bool late = false;
        bool isDone = false;
        std::optional<ClipImage> image;
    };

    void answer(QLatin1StringView type, qint64 sequence);
    void refuse();
    bool isCurrent(const QCborMap &message) const;
    void finish();
    void checkImage(const QByteArray &png);
    void reportChecked();

    ReceivedFiles &m_store;
    Send m_send;
    std::unique_ptr<Arriving> m_arriving;
    bool m_late = false;
    // In the order they arrived, which is also how they are reported.
    QList<std::shared_ptr<Check>> m_checks;
};
