#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <optional>

// Copied files: only where they are, never what is in them.
struct ClipFiles {
    // As much as a text. A path is some tens of bytes, so these are thousands of files.
    static constexpr qsizetype MaxListBytes = 1024 * 1024;
    static constexpr qint64 UnknownSize = -1;

    // Absolute, with "/" between the folders, also on Windows.
    QStringList paths;
    // Of all of them together when they were copied. Unknown with a folder among them.
    qint64 size = UnknownSize;

    // Nothing unless every one is a file or folder this computer can name safely.
    static std::optional<ClipFiles> fromPaths(const QStringList &paths);
    // As apps offer them (text/uri-list).
    static std::optional<ClipFiles> fromUriList(const QByteArray &list);
    QByteArray toUriList() const;
    QList<QUrl> urls() const;

    // As the history keeps them: the size and then a path on each line, as URLs.
    QString toSaved() const;
    // Only the first `most`, which is enough for a card.
    static std::optional<ClipFiles> fromSaved(const QString &saved, qsizetype most = MaxListBytes);
    static int countInSaved(const QString &saved) { return int(saved.count(u'\n')); }

    // The names below each other, to show. No character in them can change the order of
    // the others, so "photo gnp.exe" cannot pose as "photo exe.png".
    QString names() const;
    // The paths below each other, for apps that take only text.
    QString asText() const;
    // On one line and quoted, so no name can act as a command. Nothing when that is not possible.
    std::optional<QString> forTerminal() const;

    // Whether it makes the text around it run the other way.
    static bool changesDirection(QChar c);
    static bool isUnixPath(const QString &path);
    static bool isWindowsPath(const QString &path);
    // "//server/share/file". Opening one on Windows sends the login of the user to that server.
    static bool isServerPath(const QString &path) { return path.startsWith(QLatin1StringView("//")); }
    static QString quotedForUnix(const QString &path);
    static std::optional<QString> quotedForWindows(const QString &path);
};
