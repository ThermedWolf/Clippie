#include "clip_files.h"

#include <QDir>
#include <algorithm>

namespace {

constexpr QChar NotShown = QChar::ReplacementCharacter;

bool hasControlCharacter(const QString &path) {
    return std::any_of(path.begin(), path.end(), [](QChar c) {
        return c.category() == QChar::Other_Control || c == QChar::LineSeparator || c == QChar::ParagraphSeparator;
    });
}

// Not the backslash of Unix or the comma of PowerShell, which mean something there.
bool isPlainLetter(QChar c) {
    return c.isLetterOrNumber() || QStringLiteral("/._-+:@").contains(c);
}

// PowerShell runs $(...) between double quotes, and takes curly ones for a quote too. The
// other shell of Windows (cmd) fills in %NAME%. No way of quoting stops both of them.
bool canActInQuotes(const QString &path) {
    return path.count(u'%') > 1 || std::any_of(path.begin(), path.end(), [](QChar c) {
               return QStringLiteral("$`\u201C\u201D\u201E").contains(c);
           });
}

QString nameOf(const QString &path) {
    const QString name = path.section(u'/', -1, -1, QString::SectionSkipEmpty);
    return name.isEmpty() ? path : name;
}

bool isLocalPath(const QString &path) {
#ifdef Q_OS_WIN
    return ClipFiles::isWindowsPath(path);
#else
    return ClipFiles::isUnixPath(path);
#endif
}

QString pathOf(QUrl url) {
    if (url.scheme() != QLatin1StringView("file") || url.hasQuery() || url.hasFragment())
        return {};
    if (url.host() == QLatin1StringView("localhost"))
        url.setHost({});
    return url.toLocalFile();
}

} // namespace

bool ClipFiles::changesDirection(QChar c) {
    const char16_t code = c.unicode();
    return code == 0x061C || code == 0x200E || code == 0x200F || (code >= 0x202A && code <= 0x202E)
        || (code >= 0x2066 && code <= 0x2069);
}

bool ClipFiles::isUnixPath(const QString &path) {
    // A name that is not UTF-8 has lost some of its bytes here.
    return path.startsWith(u'/') && !isServerPath(path) && !hasControlCharacter(path) && !path.contains(QChar::ReplacementCharacter);
}

bool ClipFiles::isWindowsPath(const QString &path) {
    if (hasControlCharacter(path) || std::any_of(path.begin(), path.end(), [](QChar c) { return QStringLiteral("\\\"<>|?*").contains(c); }))
        return false;
    if (isServerPath(path)) {
        // "//./" and "//?/" are not servers: they reach devices such as a whole disk.
        const QString server = path.section(u'/', 2, 2);
        return !server.isEmpty() && server != QLatin1StringView(".") && !path.contains(u':') && !path.section(u'/', 3, 3).isEmpty();
    }
    // A second colon would name a hidden part of a file.
    const bool hasDrive = path.size() >= 3 && path.at(0) < QChar(128) && path.at(0).isLetter() && path.at(1) == u':' && path.at(2) == u'/';
    return hasDrive && path.count(u':') == 1;
}

std::optional<ClipFiles> ClipFiles::fromPaths(const QStringList &paths) {
    if (paths.isEmpty() || !std::all_of(paths.begin(), paths.end(), isLocalPath))
        return std::nullopt;
    ClipFiles files;
    files.paths = paths;
    return files;
}

std::optional<ClipFiles> ClipFiles::fromUriList(const QByteArray &list) {
    QStringList paths;
    for (const QByteArray &line : list.split('\n')) {
        // Some apps end it with a zero.
        const QByteArray uri = line.endsWith('\0') ? line.chopped(1).trimmed() : line.trimmed();
        if (uri.isEmpty() || uri.startsWith('#'))
            continue;
        paths << pathOf(QUrl::fromEncoded(uri));
        // Most lists that are not files hold web addresses, and those end here.
        if (!isLocalPath(paths.constLast()))
            return std::nullopt;
    }
    return fromPaths(paths);
}

QList<QUrl> ClipFiles::urls() const {
    QList<QUrl> urls;
    for (const QString &path : paths)
        urls << QUrl::fromLocalFile(path);
    return urls;
}

QByteArray ClipFiles::toUriList() const {
    QByteArrayList uris;
    for (const QUrl &url : urls())
        uris << url.toEncoded();
    return uris.join('\n');
}

QString ClipFiles::toSaved() const {
    return QString::number(size) + u'\n' + QString::fromLatin1(toUriList());
}

std::optional<ClipFiles> ClipFiles::fromSaved(const QString &saved, qsizetype most) {
    qsizetype end = saved.indexOf(u'\n');
    if (end < 0)
        return std::nullopt;
    const qsizetype start = end + 1;
    for (qsizetype i = 0; i < most && end >= 0; ++i)
        end = saved.indexOf(u'\n', end + 1);
    // What is saved is checked again: another program may have changed the file.
    auto files = fromUriList(saved.sliced(start, end < 0 ? saved.size() - start : end - start).toLatin1());
    bool isNumber = false;
    const qint64 size = QStringView(saved).first(start - 1).toLongLong(&isNumber);
    if (files && isNumber && size >= 0)
        files->size = size;
    return files;
}

QString ClipFiles::names() const {
    QStringList names;
    for (const QString &path : paths)
        names << nameOf(path);
    QString shown = names.join(u'\n');
    std::replace_if(shown.begin(), shown.end(), changesDirection, NotShown);
    return shown;
}

QString ClipFiles::asText() const {
    return QDir::toNativeSeparators(paths.join(u'\n'));
}

std::optional<QString> ClipFiles::forTerminal() const {
    QStringList quoted;
    for (const QString &path : paths) {
#ifdef Q_OS_WIN
        const std::optional<QString> safe = quotedForWindows(path);
        if (!safe)
            return {};
        quoted << *safe;
#else
        quoted << quotedForUnix(path);
#endif
    }
    return quoted.join(u' ');
}

QString ClipFiles::quotedForUnix(const QString &path) {
    if (std::all_of(path.begin(), path.end(), isPlainLetter))
        return path;
    QString quoted;
    for (const QChar c : path) {
        // Outside the quotes: in fish, a backslash also means something between them.
        if (c == u'\'' || c == u'\\')
            quoted += QStringLiteral("'\\%1'").arg(c);
        else
            quoted += c;
    }
    return u'\'' + quoted + u'\'';
}

// A name on Windows cannot contain a quote.
std::optional<QString> ClipFiles::quotedForWindows(const QString &path) {
    if (canActInQuotes(path))
        return {};
    QString native = QString(path).replace(u'/', u'\\');
    if (std::all_of(path.begin(), path.end(), isPlainLetter))
        return native;
    // Many programs read \" as a quote that belongs to the name.
    while (native.endsWith(u'\\'))
        native.chop(1);
    return u'"' + native + u'"';
}
