#pragma once

#include <QDateTime>
#include <QList>
#include <QSize>
#include <QSqlDatabase>
#include <QString>
#include <QVariant>
#include <functional>
#include <optional>

#include "clip_files.h"
#include "clip_image.h"
#include "history_cipher.h"

struct ClipSummary {
    QString id;
    QString preview;
    QDateTime copiedAt;
    // A private copy has no preview, only its length in characters.
    bool isPrivate = false;
    int privateLength = 0;
    // Only of an image, which has no preview text.
    QSize imageSize = {};

    // Only of files, whose names are the preview.
    int fileCount = 0;
    qint64 fileSize = ClipFiles::UnknownSize;

    bool isImage() const { return !imageSize.isEmpty(); }
    bool isFiles() const { return fileCount > 0; }
};

// Whether the user, or one of their own devices, made a copy, or a friend sent it.
enum class CopyOrigin { Own, Friend };

// The saved copies on disk, newest first. Copying something again moves it to the
// front rather than storing it twice.
class HistoryStore {
public:
    static constexpr int MaxClips = 500;
    static constexpr int PreviewLength = 300;
    // Of everything saved. Beyond this the oldest images go first.
    static constexpr qint64 MaxTotalBytes = 1024 * 1024 * 1024;
    // What friends sent gets this part of both limits, on top of them. So it never pushes
    // out the user's own copies.
    static constexpr int FriendShare = 4;

    // Tests use a lower limit.
    explicit HistoryStore(qint64 maxTotalBytes = MaxTotalBytes);
    ~HistoryStore();
    HistoryStore(const HistoryStore &) = delete;
    HistoryStore &operator=(const HistoryStore &) = delete;

    // Gives the key of the history, or nothing when it cannot be reached. It may make
    // a new key only when `mayCreate` is set, because nothing is encrypted yet.
    using KeySource = std::function<std::optional<QByteArray>(bool mayCreate)>;

    // Encrypts a history that is still readable, when `keys` gives a key. Without one
    // it stays readable; an encrypted history then does not open.
    bool open(const QString &path, const KeySource &keys = {});
    bool isEncrypted() const { return m_cipher.has_value(); }
    // The copy is always newer than `after`, whatever the clock says.
    bool add(const QString &text, const QDateTime &after = {}, CopyOrigin origin = CopyOrigin::Own);
    // Images are only saved encrypted. Without a key, text stays readable rather than
    // being lost, but a screenshot can show anything.
    bool keepsImages() const { return m_keepsImages; }
    bool addImage(const ClipImage &image, const QDateTime &after = {}, CopyOrigin origin = CopyOrigin::Own);
    // Only where they are. The same files again move to the front, with their size of now.
    bool addFiles(const ClipFiles &files, const QDateTime &after = {}, CopyOrigin origin = CopyOrigin::Own);
    // Makes a saved copy the newest one. The user picked it, so it is their own from then on.
    bool moveToFront(const QString &id, const QDateTime &after = {});
    // Copies made after `cutoff`; an invalid cutoff means all of them.
    QList<ClipSummary> recent(const QDateTime &cutoff = {}) const;
    QString text(const QString &id) const;
    // Nothing when the copy is something else.
    std::optional<ClipFiles> files(const QString &id) const;
    // The PNG of an image, and its small version. Empty when there is none.
    QByteArray image(const QString &id) const;
    QByteArray imagePreview(const QString &id) const;
    bool removeUntil(const QDateTime &cutoff);
    QDateTime newestCopy() const;
    // Now, or just after `newest` when that is not in the past. So two copies within one
    // millisecond keep their order.
    static QDateTime momentAfter(const QDateTime &newest);
    QString lastError() const { return m_lastError; }

private:
    bool run(class QSqlQuery &query, const char *action) const;
    bool execute(const QString &statement, const char *action) const;
    bool createSchema(const KeySource &keys);
    bool unlock(const KeySource &keys);
    bool encrypt(const HistoryCipher &cipher);
    bool encryptRows(const HistoryCipher &cipher);
    bool addImageTable();
    bool addFileTable();
    bool addFriendTable();
    bool touch(const QString &id, const QDateTime &after);
    // `isNew` is false when the same copy was there already: a friend does not take that over.
    bool markOrigin(const QByteArray &hash, CopyOrigin origin, bool isNew);
    QString isFrom(CopyOrigin origin) const;
    bool insertFiles(const ClipFiles &files, const QDateTime &copiedAt);
    // What goes into the column of the text; nothing when it cannot be encrypted.
    std::optional<QVariant> sealed(const QString &text) const;
    bool insertImage(const ClipImage &image, const QByteArray &hash, const QDateTime &copiedAt);
    std::optional<QString> idOf(const QByteArray &hash) const;
    QByteArray readImage(const QString &id, const char *column) const;
    bool trim();
    bool trimToCount(CopyOrigin origin);
    bool trimToTotal(CopyOrigin origin);
    std::optional<qint64> totalBytes(CopyOrigin origin) const;
    QByteArray hashOf(const QByteArray &copy) const;
    // Nothing when a saved copy cannot be decrypted.
    std::optional<QString> readText(const QVariant &stored) const;

    QString m_connection;
    QSqlDatabase m_database;
    qint64 m_maxTotalBytes;
    std::optional<HistoryCipher> m_cipher;
    bool m_keepsImages = false;
    bool m_keepsFiles = false;
    bool m_marksFriends = false;
    mutable QString m_lastError;
};
