#pragma once

#include <QDateTime>
#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <QVariant>
#include <functional>
#include <optional>

#include "history_cipher.h"

struct ClipSummary {
    QString id;
    QString preview;
    QDateTime copiedAt;
    // A private copy has no preview, only its length in characters.
    bool isPrivate = false;
    int privateLength = 0;
};

// The saved copies on disk, newest first. Copying a text again moves it to the
// front rather than storing it twice.
class HistoryStore {
public:
    static constexpr int MaxClips = 500;
    static constexpr int PreviewLength = 300;

    HistoryStore();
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
    bool add(const QString &text, const QDateTime &after = {});
    // Copies made after `cutoff`; an invalid cutoff means all of them.
    QList<ClipSummary> recent(const QDateTime &cutoff = {}) const;
    QString text(const QString &id) const;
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
    QByteArray hashOf(const QString &text) const;
    // Nothing when a saved copy cannot be decrypted.
    std::optional<QString> readText(const QVariant &stored) const;

    QString m_connection;
    QSqlDatabase m_database;
    std::optional<HistoryCipher> m_cipher;
    mutable QString m_lastError;
};
