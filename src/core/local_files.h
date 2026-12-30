#pragma once

#include <QFile>
#include <QObject>
#include <QStringList>
#include <functional>

// Asks the system about files without opening them. That can hang for minutes when a disk
// or network folder does not answer, so nobody waits for it longer than a moment.
namespace LocalFiles {

constexpr int LookLimitMs = 500;

struct Look {
    QStringList gone = {};
    // Of all of them together, or ClipFiles::UnknownSize.
    qint64 size = -1;
};

// Not for the main thread. Without an answer in time, no file counts as gone. Tests
// answer in place of the system.
using Ask = std::function<Look(const QStringList &paths)>;
Look look(const QStringList &paths, const Ask &ask = {});

// For the main thread: calls `done` there, unless `context` is gone by then.
void lookLater(const QStringList &paths, QObject *context, const std::function<void(const Look &)> &done);

enum class Opened { Yes, NoFile, Failed };
// Opens `file` for reading, but only a plain file on this computer: never a folder, a
// device, or a pipe, which could go on forever. It looks at what it opened, so nobody can
// put something else there in between. Not for the main thread.
Opened openRegular(const QString &path, QFile &file);

} // namespace LocalFiles
