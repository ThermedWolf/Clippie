#include "history_store.h"

#include <QCryptographicHash>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

#include "private_file.h"

namespace {

// Version 1 holds readable text, version 2 encrypted text.
constexpr int PlainVersion = 1;
constexpr int EncryptedVersion = 2;
// Saved encrypted, to tell that a key is the one of this history.
const QByteArray KeyCheck = QByteArrayLiteral("clippie history");

QString previewOf(const QString &text) {
    qsizetype length = std::min<qsizetype>(text.size(), HistoryStore::PreviewLength);
    // Never half of a character outside the basic plane.
    if (length > 0 && length < text.size() && text.at(length - 1).isHighSurrogate())
        --length;
    return text.first(length).trimmed();
}

} // namespace

HistoryStore::HistoryStore() : m_connection(QUuid::createUuid().toString()) {}

HistoryStore::~HistoryStore() {
    m_database.close();
    m_database = {};
    QSqlDatabase::removeDatabase(m_connection);
}

bool HistoryStore::open(const QString &path, const KeySource &keys) {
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
    if (createSchema(keys))
        return true;
    // Nothing may be written to a history that could not be opened.
    m_database.close();
    return false;
}

bool HistoryStore::execute(const QString &statement, const char *action) const {
    QSqlQuery query(m_database);
    query.prepare(statement);
    return run(query, action);
}

bool HistoryStore::createSchema(const KeySource &keys) {
    // Overwrites deleted copies in the file instead of only unlinking them.
    if (!execute(QStringLiteral("PRAGMA secure_delete = ON"), "enable secure delete"))
        return false;

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("PRAGMA user_version"));
    if (!run(query, "read schema version") || !query.next())
        return false;
    const int version = query.value(0).toInt();
    query.finish();
    if (version > EncryptedVersion) {
        m_lastError = QStringLiteral("history was written by a newer Clippie");
        return false;
    }
    if (version == EncryptedVersion)
        return unlock(keys);

    if (version < PlainVersion) {
        const QStringList statements{
            QStringLiteral("CREATE TABLE IF NOT EXISTS clips (id TEXT PRIMARY KEY, text TEXT NOT NULL,"
                           " hash BLOB NOT NULL UNIQUE, copied_at INTEGER NOT NULL)"),
            QStringLiteral("CREATE INDEX IF NOT EXISTS clips_by_time ON clips (copied_at DESC)"),
            QStringLiteral("PRAGMA user_version = %1").arg(PlainVersion),
        };
        for (const QString &statement : statements) {
            if (!execute(statement, "create schema"))
                return false;
        }
    }
    const std::optional<QByteArray> key = keys ? keys(true) : std::nullopt;
    // Read back first: a keyring can refuse to save it without reporting that, and then
    // the history could never be read again.
    if (!key || keys(false) != key) {
        if (keys)
            qWarning("history: no key could be stored, so the history is not encrypted");
        return true;
    }
    return encrypt(HistoryCipher(*key));
}

bool HistoryStore::unlock(const KeySource &keys) {
    const std::optional<QByteArray> key = keys ? keys(false) : std::nullopt;
    if (!key) {
        m_lastError = QStringLiteral("the key of the history cannot be read");
        return false;
    }
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT sealed FROM key_check"));
    if (!run(query, "read key check") || !query.next())
        return false;
    const HistoryCipher cipher(*key);
    if (cipher.decrypt(query.value(0).toByteArray()) != KeyCheck) {
        m_lastError = QStringLiteral("the history was encrypted with another key");
        return false;
    }
    m_cipher = cipher;
    return true;
}

// All or nothing, so a stop halfway leaves the readable history as it was.
bool HistoryStore::encrypt(const HistoryCipher &cipher) {
    if (!m_database.transaction()) {
        m_lastError = m_database.lastError().text();
        return false;
    }
    if (!encryptRows(cipher) || !m_database.commit()) {
        m_database.rollback();
        return false;
    }
    m_cipher = cipher;
    // Leaves nothing readable in unused parts of the file.
    execute(QStringLiteral("VACUUM"), "compact history");
    return true;
}

bool HistoryStore::encryptRows(const HistoryCipher &cipher) {
    QSqlQuery rows(m_database);
    rows.prepare(QStringLiteral("SELECT id, text FROM clips"));
    if (!run(rows, "read history"))
        return false;
    QList<std::pair<QString, QString>> clips;
    while (rows.next())
        clips.append({rows.value(0).toString(), rows.value(1).toString()});
    rows.finish();

    QSqlQuery update(m_database);
    update.prepare(QStringLiteral("UPDATE clips SET text = ?, hash = ? WHERE id = ?"));
    for (const auto &[id, text] : std::as_const(clips)) {
        const QByteArray sealed = cipher.encrypt(text.toUtf8());
        update.bindValue(0, sealed);
        update.bindValue(1, cipher.hash(text.toUtf8()));
        update.bindValue(2, id);
        if (sealed.isEmpty() || !run(update, "encrypt history"))
            return false;
    }

    if (!execute(QStringLiteral("CREATE TABLE key_check (sealed BLOB NOT NULL)"), "add key check"))
        return false;
    QSqlQuery check(m_database);
    check.prepare(QStringLiteral("INSERT INTO key_check (sealed) VALUES (?)"));
    check.addBindValue(cipher.encrypt(KeyCheck));
    return run(check, "add key check")
        && execute(QStringLiteral("PRAGMA user_version = %1").arg(EncryptedVersion), "mark history encrypted");
}

QByteArray HistoryStore::hashOf(const QString &text) const {
    return m_cipher ? m_cipher->hash(text.toUtf8())
                    : QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256);
}

std::optional<QString> HistoryStore::readText(const QVariant &stored) const {
    if (!m_cipher)
        return stored.toString();
    const std::optional<QByteArray> plain = m_cipher->decrypt(stored.toByteArray());
    return plain ? std::optional(QString::fromUtf8(*plain)) : std::nullopt;
}

QDateTime HistoryStore::momentAfter(const QDateTime &newest) {
    const QDateTime now = QDateTime::currentDateTime();
    return newest.isValid() ? std::max(now, newest.addMSecs(1)) : now;
}

bool HistoryStore::add(const QString &text, const QDateTime &after) {
    const QDateTime copiedAt = momentAfter(std::max(newestCopy(), after));

    const QVariant stored = m_cipher ? QVariant(m_cipher->encrypt(text.toUtf8())) : QVariant(text);
    if (m_cipher && stored.toByteArray().isEmpty()) {
        m_lastError = QStringLiteral("cannot encrypt the copy");
        return false;
    }

    QSqlQuery insert(m_database);
    insert.prepare(QStringLiteral("INSERT INTO clips (id, text, hash, copied_at) VALUES (?, ?, ?, ?)"
                                  " ON CONFLICT (hash) DO UPDATE SET copied_at = excluded.copied_at"));
    insert.addBindValue(QUuid::createUuidV7().toString(QUuid::WithoutBraces));
    insert.addBindValue(stored);
    insert.addBindValue(hashOf(text));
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
    query.prepare(QStringLiteral("SELECT id, text, copied_at FROM clips"
                                 " WHERE copied_at > ? ORDER BY copied_at DESC"));
    query.addBindValue(cutoff.isValid() ? cutoff.toMSecsSinceEpoch() : qint64(-1));
    QList<ClipSummary> clips;
    if (!run(query, "read history"))
        return clips;
    while (query.next()) {
        const std::optional<QString> text = readText(query.value(1));
        if (!text)
            continue;
        clips.append({query.value(0).toString(), previewOf(*text),
                      QDateTime::fromMSecsSinceEpoch(query.value(2).toLongLong())});
    }
    return clips;
}

QString HistoryStore::text(const QString &id) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT text FROM clips WHERE id = ?"));
    query.addBindValue(id);
    if (!run(query, "read copy") || !query.next())
        return {};
    return readText(query.value(0)).value_or(QString());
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
