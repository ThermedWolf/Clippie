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
#include <fcntl.h>
#include <io.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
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

#ifdef Q_OS_WIN

LocalFiles::Opened LocalFiles::openRegular(const QString &path, QFile &file) {
    if (isOnNetwork(path))
        return Opened::NoFile;
    // A link is opened itself instead of followed: it could lead to a server.
    const HANDLE handle = CreateFileW(qUtf16Printable(path), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                      OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return Opened::Failed;
    BY_HANDLE_FILE_INFORMATION found{};
    const bool isKnown = GetFileType(handle) == FILE_TYPE_DISK && GetFileInformationByHandle(handle, &found);
    if (!isKnown || found.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) {
        CloseHandle(handle);
        return Opened::NoFile;
    }
    const int descriptor = _open_osfhandle(intptr_t(handle), _O_RDONLY);
    if (descriptor < 0) {
        CloseHandle(handle);
        return Opened::Failed;
    }
    if (file.open(descriptor, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle))
        return Opened::Yes;
    _close(descriptor);
    return Opened::Failed;
}

#else

LocalFiles::Opened LocalFiles::openRegular(const QString &path, QFile &file) {
    // Without O_NONBLOCK, opening a pipe waits until somebody writes to it.
    const int descriptor = open(QFile::encodeName(path).constData(), O_RDONLY | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);
    if (descriptor < 0)
        return errno == ENXIO ? Opened::NoFile : Opened::Failed; // ENXIO is that of a socket.
    struct stat found;
    const bool isRegular = fstat(descriptor, &found) == 0 && S_ISREG(found.st_mode);
    if (isRegular && file.open(descriptor, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle))
        return Opened::Yes;
    close(descriptor);
    return isRegular ? Opened::Failed : Opened::NoFile;
}

#endif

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
