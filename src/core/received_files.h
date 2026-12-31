#pragma once

#include <QByteArrayView>
#include <QDateTime>
#include <QFile>
#include <QObject>
#include <QTimer>
#include <memory>
#include <optional>

#include "clip_files.h"
#include "files_reader.h"

// Files that are still arriving, in a folder of their own. They disappear again unless
// finish() is reached.
class ArrivingFiles {
public:
    ArrivingFiles(const QString &folder, const QList<AnnouncedFile> &files, bool fromFriend);
    ~ArrivingFiles();
    ArrivingFiles(const ArrivingFiles &) = delete;
    ArrivingFiles &operator=(const ArrivingFiles &) = delete;

    // The next bytes of all files in a row. False when they cannot be saved, or are more
    // than was announced.
    bool write(QByteArrayView data);
    bool isFromFriend() const { return m_isFromFriend; }
    // Moves them to `folder` once every byte is there.
    std::optional<ClipFiles> finish(const QString &folder);

private:
    bool startNext();

    QString m_folder;
    bool m_isFromFriend;
    QList<AnnouncedFile> m_files; // With the names they have here.
    qsizetype m_index = 0;
    qint64 m_left = 0;
    QFile m_file;
};

// Files from other devices. Other apps have to be able to open them, so they are not
// encrypted: they are in a folder only the user can read, and do not stay long.
class ReceivedFiles : public QObject {
    Q_OBJECT

public:
    static constexpr int KeptHours = 24;
    static constexpr int KeptMs = KeptHours * 60 * 60 * 1000;
    // Of all of them together. The oldest make room.
    static constexpr qint64 MaxTotalBytes = 1024 * 1024 * 1024;
    // Files of friends get this part of that, on top of it. So they never push out others.
    static constexpr int FriendShare = 4;
    // Stays free for everything else on the disk.
    static constexpr qint64 SpareBytes = 512 * 1024 * 1024;
    static constexpr int LongestName = 120;

    // Tests use other limits.
    struct Limits {
        int keptMs = KeptMs;
        qint64 totalBytes = MaxTotalBytes;
        qint64 spareBytes = SpareBytes;
    };
    explicit ReceivedFiles(const QString &folder, QObject *parent = nullptr);
    ReceivedFiles(const QString &folder, const Limits &limits, QObject *parent = nullptr);

    // Nothing when there are too many, or no room.
    std::unique_ptr<ArrivingFiles> begin(const QList<AnnouncedFile> &files, bool fromFriend = false);
    std::optional<ClipFiles> finish(ArrivingFiles &files);
    // Those that arrived until then.
    void removeUntil(const QDateTime &moment);

    // A name from another device as one that is safe on every system.
    static QString safeName(const QString &name);

private:
    QStringList folders() const;
    void removeOld();
    void makeRoom(qint64 size, bool forFriend);

    QString m_folder;
    Limits m_limits;
    QTimer m_nextRemoval;
};
