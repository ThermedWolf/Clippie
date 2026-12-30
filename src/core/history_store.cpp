#include "history_store.h"

#include <QCryptographicHash>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

#include "private_file.h"

namespace {

// Version 1 holds readable text, version 2 encrypted text, and version 3 images as well.
constexpr int PlainVersion = 1;
constexpr int EncryptedVersion = 2;
constexpr int ImagesVersion = 3;
// Saved encrypted, to tell that a key is the one of this history.
const QByteArray KeyCheck = QByteArrayLiteral("clippie history");

QString previewOf(const QString &text) {
    qsizetype length = std::min<qsizetype>(text.size(), HistoryStore::PreviewLength);
    // Never half of a character outside the basic plane.
    if (length > 0 && length < text.size() && text.at(length - 1).isHighSurrogate())
        --length;
    return text.first(length).trimmed();
}

// Ties what is encrypted to its own row and column.
QByteArray labelOf(const QString &id, const char *column) {
    return id.toUtf8() + '/' + column;
}

// What files are recognised by: where they are. The zeros keep them apart from texts.
QByteArray identityOf(const ClipFiles &files) {
    return QByteArray("\0files\0", 7) + files.toUriList();
}

// The names on the card are cut off long before this many.
constexpr qsizetype FilesOnCard = 20;

} // namespace

HistoryStore::HistoryStore(qint64 maxTotalBytes)
    : m_connection(QUuid::createUuid().toString()), m_maxTotalBytes(maxTotalBytes) {}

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
    if (version > ImagesVersion) {
        m_lastError = QStringLiteral("history was written by a newer Clippie");
        return false;
    }
    if (version >= EncryptedVersion) {
        if (!unlock(keys))
            return false;
        m_keepsFiles = addFileTable();
        m_marksFriends = addFriendTable();
        // Text can still be saved when there is no room to add the images.
        m_keepsImages = version == ImagesVersion || addImageTable();
        return true;
    }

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
    m_keepsFiles = addFileTable();
    m_marksFriends = addFriendTable();
    const std::optional<QByteArray> key = keys ? keys(true) : std::nullopt;
    // Read back first: a keyring can refuse to save it without reporting that, and then
    // the history could never be read again.
    if (!key || keys(false) != key) {
        if (keys)
            qWarning("history: no key could be stored, so the history is not encrypted");
        return true;
    }
    if (!encrypt(HistoryCipher(*key)))
        return false;
    m_keepsImages = addImageTable();
    return true;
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
    rows.prepare(m_keepsFiles ? QStringLiteral("SELECT id, text, id IN (SELECT id FROM files) FROM clips")
                              : QStringLiteral("SELECT id, text, 0 FROM clips"));
    if (!run(rows, "read history"))
        return false;
    struct Row {
        QString id;
        QByteArray text;
        QByteArray identity;
    };
    QList<Row> clips;
    while (rows.next()) {
        const QString text = rows.value(1).toString();
        const auto files = rows.value(2).toBool() ? ClipFiles::fromSaved(text) : std::nullopt;
        clips.append({rows.value(0).toString(), text.toUtf8(), files ? identityOf(*files) : text.toUtf8()});
    }
    rows.finish();

    QSqlQuery update(m_database);
    update.prepare(QStringLiteral("UPDATE clips SET text = ?, hash = ? WHERE id = ?"));
    for (const auto &[id, text, identity] : std::as_const(clips)) {
        const QByteArray sealed = cipher.encrypt(text);
        update.bindValue(0, sealed);
        update.bindValue(1, cipher.hash(identity));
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

// An older Clippie would show images as empty copies, so it must not open this.
bool HistoryStore::addImageTable() {
    if (!m_database.transaction()) {
        m_lastError = m_database.lastError().text();
        return false;
    }
    const QStringList statements{
        QStringLiteral("CREATE TABLE images (id TEXT PRIMARY KEY, picture BLOB NOT NULL, preview BLOB NOT NULL,"
                       " width INTEGER NOT NULL, height INTEGER NOT NULL)"),
        QStringLiteral("CREATE TRIGGER image_goes_with_clip AFTER DELETE ON clips"
                       " BEGIN DELETE FROM images WHERE id = old.id; END"),
        QStringLiteral("PRAGMA user_version = %1").arg(ImagesVersion),
    };
    for (const QString &statement : statements) {
        if (!execute(statement, "add images")) {
            m_database.rollback();
            return false;
        }
    }
    if (!m_database.commit()) {
        m_lastError = m_database.lastError().text();
        m_database.rollback();
        return false;
    }
    // Makes the file shrink again when images are deleted. It only counts after a VACUUM.
    if (execute(QStringLiteral("PRAGMA auto_vacuum = FULL"), "let the history shrink"))
        execute(QStringLiteral("VACUUM"), "compact history");
    return true;
}

// It only marks which copies are files. Their paths are in the column of the text, so an
// older Clippie, which ignores this table, still shows where they are.
bool HistoryStore::addFileTable() {
    return execute(QStringLiteral("CREATE TABLE IF NOT EXISTS files (id TEXT PRIMARY KEY)"), "add files")
        && execute(QStringLiteral("CREATE TRIGGER IF NOT EXISTS file_mark_goes_with_clip AFTER DELETE ON clips"
                                  " BEGIN DELETE FROM files WHERE id = old.id; END"),
                   "add files");
}

// It only marks which copies a friend sent, so an older Clippie can ignore it.
bool HistoryStore::addFriendTable() {
    return execute(QStringLiteral("CREATE TABLE IF NOT EXISTS from_friends (id TEXT PRIMARY KEY)"), "add friends' copies")
        && execute(QStringLiteral("CREATE TRIGGER IF NOT EXISTS friend_mark_goes_with_clip AFTER DELETE ON clips"
                                  " BEGIN DELETE FROM from_friends WHERE id = old.id; END"),
                   "add friends' copies");
}

bool HistoryStore::markOrigin(const QByteArray &hash, CopyOrigin origin, bool isNew) {
    if (!m_marksFriends || (origin == CopyOrigin::Friend && !isNew))
        return true;
    QSqlQuery query(m_database);
    query.prepare(origin == CopyOrigin::Friend
                      ? QStringLiteral("INSERT OR IGNORE INTO from_friends (id) SELECT id FROM clips WHERE hash = ?")
                      : QStringLiteral("DELETE FROM from_friends WHERE id = (SELECT id FROM clips WHERE hash = ?)"));
    query.addBindValue(hash);
    return run(query, "mark copy");
}

// A condition on `clips`.
QString HistoryStore::isFrom(CopyOrigin origin) const {
    if (!m_marksFriends)
        return origin == CopyOrigin::Own ? QStringLiteral("1") : QStringLiteral("0");
    return origin == CopyOrigin::Own ? QStringLiteral("clips.id NOT IN (SELECT id FROM from_friends)")
                                     : QStringLiteral("clips.id IN (SELECT id FROM from_friends)");
}

QByteArray HistoryStore::hashOf(const QByteArray &copy) const {
    return m_cipher ? m_cipher->hash(copy) : QCryptographicHash::hash(copy, QCryptographicHash::Sha256);
}

std::optional<QVariant> HistoryStore::sealed(const QString &text) const {
    if (!m_cipher)
        return QVariant(text);
    const QByteArray encrypted = m_cipher->encrypt(text.toUtf8());
    if (!encrypted.isEmpty())
        return QVariant(encrypted);
    m_lastError = QStringLiteral("cannot encrypt the copy");
    return std::nullopt;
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

bool HistoryStore::add(const QString &text, const QDateTime &after, CopyOrigin origin) {
    const QDateTime copiedAt = momentAfter(std::max(newestCopy(), after));

    const std::optional<QVariant> stored = sealed(text);
    if (!stored)
        return false;

    const QByteArray hash = hashOf(text.toUtf8());
    const bool isNew = !idOf(hash);
    QSqlQuery insert(m_database);
    insert.prepare(QStringLiteral("INSERT INTO clips (id, text, hash, copied_at) VALUES (?, ?, ?, ?)"
                                  " ON CONFLICT (hash) DO UPDATE SET copied_at = excluded.copied_at"));
    insert.addBindValue(QUuid::createUuidV7().toString(QUuid::WithoutBraces));
    insert.addBindValue(*stored);
    insert.addBindValue(hash);
    insert.addBindValue(copiedAt.toMSecsSinceEpoch());
    return run(insert, "save copy") && markOrigin(hash, origin, isNew) && trim();
}

bool HistoryStore::addImage(const ClipImage &image, const QDateTime &after, CopyOrigin origin) {
    if (!m_keepsImages) {
        m_lastError = QStringLiteral("images are only saved encrypted");
        return false;
    }
    const QByteArray hash = m_cipher->hash(image.png);
    if (const auto id = idOf(hash))
        return touch(*id, after) && markOrigin(hash, origin, false);

    if (!m_database.transaction()) {
        m_lastError = m_database.lastError().text();
        return false;
    }
    if (!insertImage(image, hash, momentAfter(std::max(newestCopy(), after))) || !markOrigin(hash, origin, true)
        || !m_database.commit()) {
        m_database.rollback();
        return false;
    }
    return trim();
}

bool HistoryStore::addFiles(const ClipFiles &files, const QDateTime &after, CopyOrigin origin) {
    if (!m_keepsFiles) {
        m_lastError = QStringLiteral("there is no room for files");
        return false;
    }
    const QByteArray hash = hashOf(identityOf(files));
    const bool isNew = !idOf(hash);
    if (!m_database.transaction()) {
        m_lastError = m_database.lastError().text();
        return false;
    }
    if (!insertFiles(files, momentAfter(std::max(newestCopy(), after))) || !markOrigin(hash, origin, isNew)
        || !m_database.commit()) {
        m_database.rollback();
        return false;
    }
    return trim();
}

bool HistoryStore::insertFiles(const ClipFiles &files, const QDateTime &copiedAt) {
    const std::optional<QVariant> stored = sealed(files.toSaved());
    if (!stored)
        return false;
    const QByteArray hash = hashOf(identityOf(files));
    QSqlQuery clip(m_database);
    clip.prepare(QStringLiteral("INSERT INTO clips (id, text, hash, copied_at) VALUES (?, ?, ?, ?)"
                                " ON CONFLICT (hash) DO UPDATE SET text = excluded.text, copied_at = excluded.copied_at"));
    clip.addBindValue(QUuid::createUuidV7().toString(QUuid::WithoutBraces));
    clip.addBindValue(*stored);
    clip.addBindValue(hash);
    clip.addBindValue(copiedAt.toMSecsSinceEpoch());
    QSqlQuery mark(m_database);
    mark.prepare(QStringLiteral("INSERT OR IGNORE INTO files (id) SELECT id FROM clips WHERE hash = ?"));
    mark.addBindValue(hash);
    return run(clip, "save files") && run(mark, "save files");
}

bool HistoryStore::insertImage(const ClipImage &image, const QByteArray &hash, const QDateTime &copiedAt) {
    const QString id = QUuid::createUuidV7().toString(QUuid::WithoutBraces);
    const QByteArray noText = m_cipher->encrypt({});
    const QByteArray picture = m_cipher->encrypt(image.png, labelOf(id, "picture"));
    const QByteArray preview = m_cipher->encrypt(image.preview, labelOf(id, "preview"));
    if (noText.isEmpty() || picture.isEmpty() || preview.isEmpty()) {
        m_lastError = QStringLiteral("cannot encrypt the image");
        return false;
    }
    QSqlQuery clip(m_database);
    clip.prepare(QStringLiteral("INSERT INTO clips (id, text, hash, copied_at) VALUES (?, ?, ?, ?)"));
    clip.addBindValue(id);
    clip.addBindValue(noText);
    clip.addBindValue(hash);
    clip.addBindValue(copiedAt.toMSecsSinceEpoch());
    QSqlQuery pictures(m_database);
    pictures.prepare(QStringLiteral("INSERT INTO images (id, picture, preview, width, height) VALUES (?, ?, ?, ?, ?)"));
    pictures.addBindValue(id);
    pictures.addBindValue(picture);
    pictures.addBindValue(preview);
    pictures.addBindValue(image.size.width());
    pictures.addBindValue(image.size.height());
    return run(clip, "save image") && run(pictures, "save image");
}

std::optional<QString> HistoryStore::idOf(const QByteArray &hash) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT id FROM clips WHERE hash = ?"));
    query.addBindValue(hash);
    if (!run(query, "look for copy") || !query.next())
        return std::nullopt;
    return query.value(0).toString();
}

bool HistoryStore::moveToFront(const QString &id, const QDateTime &after) {
    if (!touch(id, after))
        return false;
    if (!m_marksFriends)
        return true;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("DELETE FROM from_friends WHERE id = ?"));
    query.addBindValue(id);
    return run(query, "mark copy");
}

bool HistoryStore::touch(const QString &id, const QDateTime &after) {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("UPDATE clips SET copied_at = ? WHERE id = ?"));
    query.addBindValue(momentAfter(std::max(newestCopy(), after)).toMSecsSinceEpoch());
    query.addBindValue(id);
    return run(query, "move copy");
}

bool HistoryStore::trim() {
    for (const CopyOrigin origin : {CopyOrigin::Own, CopyOrigin::Friend})
        if (!trimToCount(origin) || (m_keepsImages && !trimToTotal(origin)))
            return false;
    return true;
}

bool HistoryStore::trimToCount(CopyOrigin origin) {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("DELETE FROM clips WHERE %1 AND id NOT IN"
                                 " (SELECT id FROM clips WHERE %1 ORDER BY copied_at DESC LIMIT ?)").arg(isFrom(origin)));
    query.addBindValue(origin == CopyOrigin::Own ? MaxClips : MaxClips / FriendShare);
    return run(query, "trim history");
}

// The oldest images go first, then the oldest texts, but never the newest copy.
bool HistoryStore::trimToTotal(CopyOrigin origin) {
    const qint64 limit = origin == CopyOrigin::Own ? m_maxTotalBytes : m_maxTotalBytes / FriendShare;
    for (;;) {
        const std::optional<qint64> total = totalBytes(origin);
        if (!total)
            return false;
        if (*total <= limit)
            return true;
        QSqlQuery query(m_database);
        query.prepare(QStringLiteral("DELETE FROM clips WHERE id = (SELECT clips.id FROM clips"
                                     " LEFT JOIN images ON images.id = clips.id"
                                     " WHERE %1 AND copied_at < (SELECT max(copied_at) FROM clips WHERE %1)"
                                     " ORDER BY images.id IS NULL, copied_at LIMIT 1)").arg(isFrom(origin)));
        if (!run(query, "trim history"))
            return false;
        if (query.numRowsAffected() < 1)
            return true;
    }
}

// SQLite knows the length of a blob without reading it.
std::optional<qint64> HistoryStore::totalBytes(CopyOrigin origin) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT coalesce(sum(length(text) + coalesce(length(picture) + length(preview), 0)), 0)"
                                 " FROM clips LEFT JOIN images ON images.id = clips.id WHERE %1").arg(isFrom(origin)));
    if (!run(query, "measure history") || !query.next())
        return std::nullopt;
    return query.value(0).toLongLong();
}

QList<ClipSummary> HistoryStore::recent(const QDateTime &cutoff) const {
    QSqlQuery query(m_database);
    query.setForwardOnly(true);
    // Each has a table only when there was room to add it.
    const QString isFiles = m_keepsFiles ? QStringLiteral("clips.id IN (SELECT id FROM files)") : QStringLiteral("0");
    const QString size = m_keepsImages ? QStringLiteral("width, height") : QStringLiteral("NULL, NULL");
    const QString images = m_keepsImages ? QStringLiteral("LEFT JOIN images ON images.id = clips.id") : QString();
    query.prepare(QStringLiteral("SELECT clips.id, text, copied_at, %1, %2 FROM clips %3"
                                 " WHERE copied_at > ? ORDER BY copied_at DESC").arg(isFiles, size, images));
    query.addBindValue(cutoff.isValid() ? cutoff.toMSecsSinceEpoch() : qint64(-1));
    QList<ClipSummary> clips;
    if (!run(query, "read history"))
        return clips;
    while (query.next()) {
        const std::optional<QString> text = readText(query.value(1));
        if (!text)
            continue;
        ClipSummary clip{query.value(0).toString(), {}, QDateTime::fromMSecsSinceEpoch(query.value(2).toLongLong())};
        if (query.value(3).toBool()) {
            const std::optional<ClipFiles> files = ClipFiles::fromSaved(*text, FilesOnCard);
            if (!files)
                continue;
            clip.preview = previewOf(files->names());
            clip.fileCount = ClipFiles::countInSaved(*text);
            clip.fileSize = files->size;
        } else {
            clip.preview = previewOf(*text);
        }
        if (!query.isNull(4))
            clip.imageSize = {query.value(4).toInt(), query.value(5).toInt()};
        clips.append(clip);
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

std::optional<ClipFiles> HistoryStore::files(const QString &id) const {
    if (!m_keepsFiles)
        return std::nullopt;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT 1 FROM files WHERE id = ?"));
    query.addBindValue(id);
    return run(query, "read files") && query.next() ? ClipFiles::fromSaved(text(id)) : std::nullopt;
}

QByteArray HistoryStore::image(const QString &id) const {
    return readImage(id, "picture");
}

QByteArray HistoryStore::imagePreview(const QString &id) const {
    return readImage(id, "preview");
}

QByteArray HistoryStore::readImage(const QString &id, const char *column) const {
    if (!m_keepsImages)
        return {};
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT %1 FROM images WHERE id = ?").arg(QLatin1StringView(column)));
    query.addBindValue(id);
    if (!run(query, "read image") || !query.next())
        return {};
    return m_cipher->decrypt(query.value(0).toByteArray(), labelOf(id, column)).value_or(QByteArray());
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
