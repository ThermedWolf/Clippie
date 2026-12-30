#include "received_files.h"

#include <QDir>
#include <QDirIterator>
#include <QSet>
#include <QStorageInfo>
#include <QUuid>
#include <algorithm>

namespace {

constexpr auto OwnerOnly = QFile::ReadOwner | QFile::WriteOwner;
constexpr QLatin1StringView Arriving("arriving-");
// After the moment, for files that a friend sent.
constexpr QLatin1StringView OfFriend("-friend-");
// Most systems take 255 bytes.
constexpr qsizetype LongestNameBytes = 240;

QString randomName() {
    return QUuid::createUuid().toString(QUuid::Id128);
}

// The name of a folder starts with when its files arrived.
qint64 arrivalOf(const QString &folder) {
    return folder.section(u'-', 0, 0).toLongLong();
}

bool makePrivateFolder(const QString &path) {
    constexpr auto OwnersFolder = OwnerOnly | QFile::ExeOwner;
    const QString parent = QFileInfo(path).path();
    const bool hasParent = QFileInfo::exists(parent)
        || (QDir().mkpath(QFileInfo(parent).path()) && QDir().mkdir(parent, OwnersFolder));
    return hasParent && QDir().mkdir(path, OwnersFolder);
}

qint64 sizeOf(const QString &folder) {
    qint64 size = 0;
    for (QDirIterator files(folder, QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks); files.hasNext();)
        size += files.nextFileInfo().size();
    return size;
}

bool isUnsafe(QChar c) {
    return c.category() == QChar::Other_Control || c == QChar::LineSeparator || c == QChar::ParagraphSeparator
        || c == QChar::ReplacementCharacter || ClipFiles::changesDirection(c) || QStringLiteral("<>:\"/\\|?*").contains(c);
}

// Windows takes these for a device, whatever comes after the dot.
bool isDeviceName(const QString &name) {
    const QString base = name.section(u'.', 0, 0).trimmed().toUpper();
    static const QSet<QString> devices{QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"), QStringLiteral("NUL"),
                                       QStringLiteral("CONIN$"), QStringLiteral("CONOUT$")};
    // The small digits count as well.
    const bool isPort = base.size() == 4 && (base.startsWith(QLatin1StringView("COM")) || base.startsWith(QLatin1StringView("LPT")))
        && (base.at(3).isDigit() || QStringLiteral("\u00B9\u00B2\u00B3").contains(base.at(3)));
    return devices.contains(base) || isPort;
}

QString withoutEnd(QString name) {
    while (name.endsWith(u'.') || name.endsWith(u' '))
        name.chop(1);
    return name;
}

// Where the extension starts, or the end when there is none worth keeping.
qsizetype extensionOf(const QString &name) {
    constexpr qsizetype LongestExtension = 12;
    const qsizetype dot = name.lastIndexOf(u'.');
    return dot > 0 && name.size() - dot <= LongestExtension ? dot : name.size();
}

QString shortened(const QString &name) {
    const qsizetype dot = extensionOf(name);
    QString base = name.first(dot);
    const QString extension = name.sliced(dot);
    while (base.size() + extension.size() > ReceivedFiles::LongestName || (base + extension).toUtf8().size() > LongestNameBytes)
        base.chop(1);
    if (!base.isEmpty() && base.back().isHighSurrogate())
        base.chop(1);
    return base + extension;
}

// Some systems see "a.txt" and "A.txt" as the same file.
QString uniqueName(const QString &name, QSet<QString> &taken) {
    const qsizetype dot = extensionOf(name);
    QString unique = name;
    for (int i = 2; taken.contains(unique.toCaseFolded()); ++i)
        unique = QStringLiteral("%1 (%2)").arg(name.first(dot)).arg(i) + name.sliced(dot);
    taken.insert(unique.toCaseFolded());
    return unique;
}

// Windows then warns before it runs a program, as with one from the internet.
void markAsDownloaded([[maybe_unused]] const QString &path) {
#ifdef Q_OS_WIN
    QFile mark(path + QStringLiteral(":Zone.Identifier"));
    if (mark.open(QIODevice::WriteOnly))
        mark.write("[ZoneTransfer]\r\nZoneId=3\r\n");
#endif
}

} // namespace

ArrivingFiles::ArrivingFiles(const QString &folder, const QList<AnnouncedFile> &files, bool fromFriend)
    : m_folder(folder), m_isFromFriend(fromFriend), m_files(files) {
    QSet<QString> taken;
    for (AnnouncedFile &file : m_files)
        file.name = uniqueName(ReceivedFiles::safeName(file.name), taken);
}

ArrivingFiles::~ArrivingFiles() {
    m_file.close();
    if (!m_folder.isEmpty())
        QDir(m_folder).removeRecursively();
}

bool ArrivingFiles::startNext() {
    // What is still in memory may not fit on the disk any more.
    if (m_file.isOpen() && !m_file.flush())
        return false;
    m_file.close();
    m_file.setFileName(m_folder + u'/' + m_files.at(m_index).name);
    // Never as a program, and never over something that is there.
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::NewOnly, OwnerOnly))
        return false;
    markAsDownloaded(m_file.fileName());
    m_left = m_files.at(m_index).size;
    ++m_index;
    return true;
}

bool ArrivingFiles::write(QByteArrayView data) {
    while (!data.isEmpty()) {
        if (m_left == 0) {
            if (m_index == m_files.size() || !startNext())
                return false;
            continue;
        }
        const QByteArrayView now = data.first(std::min<qint64>(m_left, data.size()));
        if (m_file.write(now.data(), now.size()) != now.size())
            return false;
        m_left -= now.size();
        data = data.sliced(now.size());
    }
    return true;
}

std::optional<ClipFiles> ArrivingFiles::finish(const QString &folder) {
    while (m_left == 0 && m_index < m_files.size() && m_files.at(m_index).size == 0)
        if (!startNext())
            return std::nullopt;
    if (m_left > 0 || m_index < m_files.size() || !m_file.flush())
        return std::nullopt;
    m_file.close();
    if (!QDir().rename(m_folder, folder))
        return std::nullopt;
    m_folder = folder;
    QStringList paths;
    qint64 size = 0;
    for (const AnnouncedFile &file : std::as_const(m_files)) {
        paths << folder + u'/' + file.name;
        size += file.size;
    }
    std::optional<ClipFiles> files = ClipFiles::fromPaths(paths);
    if (files) {
        files->size = size;
        m_folder.clear(); // They stay.
    }
    return files;
}

ReceivedFiles::ReceivedFiles(const QString &folder, QObject *parent) : ReceivedFiles(folder, Limits(), parent) {}

ReceivedFiles::ReceivedFiles(const QString &folder, const Limits &limits, QObject *parent)
    : QObject(parent), m_folder(folder), m_limits(limits) {
    m_nextRemoval.setSingleShot(true);
    connect(&m_nextRemoval, &QTimer::timeout, this, &ReceivedFiles::removeOld);
    // Left behind when Clippie ended while they arrived.
    const QStringList unfinished = QDir(m_folder).entryList({Arriving + u'*'}, QDir::Dirs);
    for (const QString &name : unfinished)
        QDir(m_folder + u'/' + name).removeRecursively();
    removeOld();
}

// Oldest first.
QStringList ReceivedFiles::folders() const {
    QStringList names = QDir(m_folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    names.removeIf([](const QString &name) { return name.startsWith(Arriving) || arrivalOf(name) <= 0; });
    std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return arrivalOf(a) < arrivalOf(b); });
    return names;
}

void ReceivedFiles::removeUntil(const QDateTime &moment) {
    const QStringList names = folders();
    for (const QString &name : names)
        if (arrivalOf(name) <= moment.toMSecsSinceEpoch())
            QDir(m_folder + u'/' + name).removeRecursively();
}

void ReceivedFiles::removeOld() {
    const QDateTime now = QDateTime::currentDateTime();
    removeUntil(now.addMSecs(-m_limits.keptMs));
    const QStringList names = folders();
    // At most the usual time, also when the clock was wrong as they arrived.
    if (!names.isEmpty())
        m_nextRemoval.start(int(std::clamp<qint64>(arrivalOf(names.constFirst()) + m_limits.keptMs - now.toMSecsSinceEpoch(), 1, m_limits.keptMs)));
}

void ReceivedFiles::makeRoom(qint64 size, bool forFriend) {
    QStringList names = folders();
    names.removeIf([forFriend](const QString &name) { return name.contains(OfFriend) != forFriend; });
    const qint64 limit = forFriend ? m_limits.totalBytes / FriendShare : m_limits.totalBytes;
    qint64 total = size;
    for (const QString &name : names)
        total += sizeOf(m_folder + u'/' + name);
    for (const QString &name : names) {
        if (total <= limit)
            return;
        const QString oldest = m_folder + u'/' + name;
        total -= sizeOf(oldest);
        QDir(oldest).removeRecursively();
    }
}

std::unique_ptr<ArrivingFiles> ReceivedFiles::begin(const QList<AnnouncedFile> &files, bool fromFriend) {
    qint64 size = 0;
    for (const AnnouncedFile &file : files) {
        if (file.size < 0 || file.size > FilesReader::MaxBytes - size)
            return nullptr;
        size += file.size;
    }
    const QString folder = m_folder + u'/' + Arriving + randomName();
    if (files.isEmpty() || files.size() > FilesReader::MostFiles || !makePrivateFolder(folder))
        return nullptr;
    auto arriving = std::make_unique<ArrivingFiles>(folder, files, fromFriend);
    makeRoom(size, fromFriend);
    if (QStorageInfo(folder).bytesAvailable() < size + m_limits.spareBytes)
        return nullptr;
    return arriving;
}

std::optional<ClipFiles> ReceivedFiles::finish(ArrivingFiles &files) {
    const QString arrival = QString::number(QDateTime::currentMSecsSinceEpoch());
    const std::optional<ClipFiles> finished = files.finish(m_folder + u'/' + arrival + (files.isFromFriend() ? OfFriend : QLatin1StringView("-")) + randomName());
    if (finished && !m_nextRemoval.isActive())
        m_nextRemoval.start(m_limits.keptMs);
    return finished;
}

QString ReceivedFiles::safeName(const QString &name) {
    // Half a character becomes a question mark this way.
    QString safe = QString::fromUtf8(name.toUtf8());
    std::replace_if(safe.begin(), safe.end(), isUnsafe, u'_');
    safe = withoutEnd(shortened(withoutEnd(safe.trimmed())));
    if (safe.isEmpty())
        return QStringLiteral("file");
    return isDeviceName(safe) ? u'_' + safe : safe;
}
