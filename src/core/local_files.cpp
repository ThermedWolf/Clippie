#include "local_files.h"

#include <QCoreApplication>
#include <QPointer>
#include <QThreadPool>
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <thread>

#include "clip_files.h"
#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <QFile>
#include <cerrno>
#include <sys/stat.h>
#endif

namespace {

// Each one that hangs keeps a thread. When there are this many, no more are asked.
constexpr int MostHanging = 4;
std::atomic<int> running = 0;

struct Answer {
    bool isGone = false;
    qint64 size = ClipFiles::UnknownSize;
};

#ifdef Q_OS_WIN

bool isOnNetwork(const QString &path) {
    return ClipFiles::isServerPath(path) || GetDriveTypeW(qUtf16Printable(path.first(2) + u'\\')) == DRIVE_REMOTE;
}

// Of a link, this tells about the link itself, so it cannot lead to a server either.
Answer ask(const QString &path) {
    if (isOnNetwork(path))
        return {};
    WIN32_FILE_ATTRIBUTE_DATA found;
    if (!GetFileAttributesExW(qUtf16Printable(path), GetFileExInfoStandard, &found)) {
        const DWORD error = GetLastError();
        return {.isGone = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND};
    }
    if (found.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
        return {};
    return {.size = qint64(quint64(found.nFileSizeHigh) << 32 | found.nFileSizeLow)};
}

#else

Answer ask(const QString &path) {
    struct stat found;
    if (stat(QFile::encodeName(path).constData(), &found) != 0)
        return {.isGone = errno == ENOENT || errno == ENOTDIR};
    return {.size = S_ISREG(found.st_mode) ? qint64(found.st_size) : ClipFiles::UnknownSize};
}

#endif

LocalFiles::Look askAll(const QStringList &paths) {
    LocalFiles::Look look{.size = 0};
    for (const QString &path : paths) {
        const Answer answer = ask(path);
        if (answer.isGone)
            look.gone << path;
        const bool isKnown = look.size >= 0 && answer.size >= 0;
        if (!isKnown || qAddOverflow(look.size, answer.size, &look.size))
            look.size = ClipFiles::UnknownSize;
    }
    return look;
}

} // namespace

LocalFiles::Look LocalFiles::look(const QStringList &paths, const Ask &ask) {
    if (++running > MostHanging) {
        --running;
        return {};
    }
    const auto answer = std::make_shared<std::promise<Look>>();
    std::future<Look> look = answer->get_future();
    // On its own: a thread of a pool that hangs would keep Clippie from quitting.
    std::thread([answer, paths, ask] {
        answer->set_value(ask ? ask(paths) : askAll(paths));
        --running;
    }).detach();
    return look.wait_for(std::chrono::milliseconds(LookLimitMs)) == std::future_status::ready ? look.get() : Look{};
}

void LocalFiles::lookLater(const QStringList &paths, QObject *context, const std::function<void(const Look &)> &done) {
    QThreadPool::globalInstance()->start([paths, guard = QPointer(context), app = QCoreApplication::instance(), done] {
        const Look found = look(paths);
        // Through the app: `context` may be gone by now.
        QMetaObject::invokeMethod(app, [guard, done, found] {
            if (guard)
                done(found);
        });
    });
}
