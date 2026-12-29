#include "history_store.h"

#include <QCryptographicHash>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

#include "private_file.h"

namespace {

constexpr int SchemaVersion = 1;

} // namespace

HistoryStore::HistoryStore() : m_connection(QUuid::createUuid().toString()) {}

HistoryStore::~HistoryStore() {
    m_database.close();
    m_database = {};
    QSqlDatabase::removeDatabase(m_connection);
}

bool HistoryStore::open(const QString &path) {
    // SQLite would create it with the default permissions, so it is made here first.
    if (!createPrivateFile(path)) {
        m_lastError = QStringLiteral("cannot create %1").arg(path);
        return false;
    }
    m_database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connection);
    m_database.setDatabaseName(path);
    if (!m_database.open()) {
        m_lastError = m_database.lastError().text();
        return false;
    }
    return createSchema();
}

bool HistoryStore::createSchema() {
    QSqlQuery query(m_database);
    // Overwrites deleted copies in the file instead of only unlinking them.
    query.prepare(QStringLiteral("PRAGMA secure_delete = ON"));
    if (!run(query, "enable secure delete"))
        return false;
    query.finish();

    query.prepare(QStringLiteral("PRAGMA user_version"));
    if (!run(query, "read schema version") || !query.next())
        return false;
    const int version = query.value(0).toInt();
    query.finish();
    if (version == SchemaVersion)
        return true;
    if (version > SchemaVersion) {
        m_lastError = QStringLiteral("history was written by a newer Clippie");
        return false;
    }

    const QStringList statements{
        QStringLiteral("CREATE TABLE IF NOT EXISTS clips (id TEXT PRIMARY KEY, text TEXT NOT NULL,"
                       " hash BLOB NOT NULL UNIQUE, copied_at INTEGER NOT NULL)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS clips_by_time ON clips (copied_at DESC)"),
        QStringLiteral("PRAGMA user_version = %1").arg(SchemaVersion),
    };
    for (const QString &statement : statements) {
        query.prepare(statement);
        if (!run(query, "create schema"))
            return false;
        query.finish();
    }
    return true;
}

QDateTime HistoryStore::momentAfter(const QDateTime &newest) {
    const QDateTime now = QDateTime::currentDateTime();
    return newest.isValid() ? std::max(now, newest.addMSecs(1)) : now;
}

bool HistoryStore::add(const QString &text, const QDateTime &after) {
    const QDateTime copiedAt = momentAfter(std::max(newestCopy(), after));

    QSqlQuery insert(m_database);
    insert.prepare(QStringLiteral("INSERT INTO clips (id, text, hash, copied_at) VALUES (?, ?, ?, ?)"
                                  " ON CONFLICT (hash) DO UPDATE SET copied_at = excluded.copied_at"));
    insert.addBindValue(QUuid::createUuidV7().toString(QUuid::WithoutBraces));
    insert.addBindValue(text);
    insert.addBindValue(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256));
    insert.addBindValue(copiedAt.toMSecsSinceEpoch());
    if (!run(insert, "save copy"))
        return false;

    QSqlQuery trim(m_database);
    trim.prepare(QStringLiteral("DELETE FROM clips WHERE id NOT IN"
                                " (SELECT id FROM clips ORDER BY copied_at DESC LIMIT ?)"));
    trim.addBindValue(MaxClips);
    return run(trim, "trim history");
}

QList<ClipSummary> HistoryStore::recent(const QDateTime &cutoff) const {
    QSqlQuery query(m_database);
    query.setForwardOnly(true);
    query.prepare(QStringLiteral("SELECT id, substr(text, 1, ?), copied_at FROM clips"
                                 " WHERE copied_at > ? ORDER BY copied_at DESC"));
    query.addBindValue(PreviewLength);
    query.addBindValue(cutoff.isValid() ? cutoff.toMSecsSinceEpoch() : qint64(-1));
    QList<ClipSummary> clips;
    if (!run(query, "read history"))
        return clips;
    while (query.next()) {
        clips.append({query.value(0).toString(), query.value(1).toString().trimmed(),
                      QDateTime::fromMSecsSinceEpoch(query.value(2).toLongLong())});
    }
    return clips;
}

QString HistoryStore::text(const QString &id) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT text FROM clips WHERE id = ?"));
    query.addBindValue(id);
    return run(query, "read copy") && query.next() ? query.value(0).toString() : QString();
}

bool HistoryStore::removeUntil(const QDateTime &cutoff) {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("DELETE FROM clips WHERE copied_at <= ?"));
    query.addBindValue(cutoff.toMSecsSinceEpoch());
    return run(query, "clear history");
}

QDateTime HistoryStore::newestCopy() const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT max(copied_at) FROM clips"));
    if (!run(query, "read newest copy") || !query.next() || query.isNull(0))
        return {};
    return QDateTime::fromMSecsSinceEpoch(query.value(0).toLongLong());
}

// Logs what failed, never the copied text itself.
bool HistoryStore::run(QSqlQuery &query, const char *action) const {
    if (query.exec())
        return true;
    m_lastError = query.lastError().text();
    qWarning("history: could not %s: %s", action, qPrintable(m_lastError));
    return false;
}
