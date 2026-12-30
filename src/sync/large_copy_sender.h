#pragma once

#include <QByteArray>
#include <QCborMap>
#include <QList>
#include <QObject>
#include <QStringList>
#include <functional>
#include <optional>

class FilesReader;
struct AnnouncedFile;

// Sends images and files to one device, one after the other. The other side asks for each
// part, so texts and passwords go in between, and a slow device is never flooded.
class LargeCopySender : public QObject {
    Q_OBJECT

public:
    static constexpr qsizetype PartBytes = 512 * 1024;
    // For a device that is away. They are in memory all that time.
    static constexpr int MostWaiting = 9;
    static constexpr qsizetype MostWaitingBytes = 50 * 1024 * 1024;

    enum Problem { NotAllowed, NotArrived };
    Q_ENUM(Problem)

    struct Link {
        std::function<void(const QCborMap &)> send;
        std::function<qint64()> nextSequence;
    };
    explicit LargeCopySender(const Link &link, QObject *parent = nullptr);

    void addImage(const QByteArray &png);
    // Only while the device is there: files are not kept for later.
    void addFiles(const QStringList &paths);
    // The device is there, and takes copies.
    void setReady();
    // It is gone. An image goes again later, and files do not.
    void setAway();
    // Also what is on its way.
    void forget();
    void forgetFiles();
    // Something newer was copied, so what still waits must not replace it there.
    void overtake();
    // Whether the next move is up to the other device.
    bool awaitsAnswer() const { return m_awaitsAnswer; }
    // Its answers to what this one sends. Others are ignored.
    void handle(const QCborMap &message);

signals:
    void answerAwaited();
    void answered();
    // It will not go again.
    void notSent(LargeCopySender::Problem problem, bool isImage);

private:
    struct LargeCopy {
        // One of these.
        QByteArray png = {};
        QStringList files = {};
        bool late = false;
        int attempts = 0;

        bool isImage() const { return !png.isEmpty(); }
    };

    void add(LargeCopy copy);
    void limitWaiting();
    void sendNext();
    void announce(const QList<AnnouncedFile> &files);
    void sendPart();
    void ask(const QCborMap &message);
    QCborMap messageOfCurrent(QLatin1StringView type) const;
    void finishCurrent();
    void dropCurrent(Problem problem);
    void stopCurrent();

    Link m_link;
    bool m_ready = false;
    QList<LargeCopy> m_waiting;
    std::optional<LargeCopy> m_current;
    qint64 m_sequence = 0;
    qint64 m_sent = 0;
    qint64 m_size = 0;
    FilesReader *m_reader = nullptr;
    bool m_awaitsAnswer = false;
};
