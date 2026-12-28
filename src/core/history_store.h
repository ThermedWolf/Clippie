#pragma once

#include <QDateTime>
#include <QList>
#include <QSqlDatabase>
#include <QString>

struct ClipSummary {
    QString id;
    QString preview;
    QDateTime copiedAt;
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

    bool open(const QString &path);
    bool add(const QString &text);
    // Copies made after `cutoff`; an invalid cutoff means all of them.
    QList<ClipSummary> recent(const QDateTime &cutoff = {}) const;
    QString text(const QString &id) const;
    bool removeUntil(const QDateTime &cutoff);
    QDateTime newestCopy() const;
    QString lastError() const { return m_lastError; }

private:
    bool run(class QSqlQuery &query, const char *action) const;
    bool createSchema();

    QString m_connection;
    QSqlDatabase m_database;
    mutable QString m_lastError;
};
