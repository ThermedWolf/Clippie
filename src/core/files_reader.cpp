#include "files_reader.h"

#include <QFile>
#include <QFileInfo>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

#include "local_files.h"

namespace {

constexpr int AnswerLimitMs = 10000;

} // namespace

// Shared with the thread at work, which may outlive the reader.
struct FilesReader::State {
    std::mutex mutex;
    FilesReader *reader = nullptr; // Null once it is gone.

    // Only for the one thread at work.
    QStringList paths;
    QList<AnnouncedFile> files;
    qsizetype index = 0;
    std::unique_ptr<QFile> file;

    void answer(const std::function<void(FilesReader &)> &tell) {
        const std::lock_guard lock(mutex);
        if (reader)
            QMetaObject::invokeMethod(reader, [reader = reader, tell] {
                reader->m_limit.stop();
                tell(*reader);
            }, Qt::QueuedConnection);
    }
    void fail(Problem problem) {
        answer([problem](FilesReader &reader) { emit reader.failed(problem); });
    }

    void look() {
        if (paths.size() > MostFiles)
            return fail(NotAllowed);
        qint64 left = MaxBytes;
        for (const QString &path : std::as_const(paths)) {
            QFile opened;
            const LocalFiles::Opened result = LocalFiles::openRegular(path, opened);
            if (result != LocalFiles::Opened::Yes)
                return fail(result == LocalFiles::Opened::NoFile ? NotAllowed : Unreadable);
            left -= opened.size();
            if (left < 0)
                return fail(NotAllowed);
            files << AnnouncedFile{QFileInfo(path).fileName(), opened.size()};
        }
        answer([files = files](FilesReader &reader) { emit reader.opened(files); });
    }

    // The file can have been replaced since it was announced, so the open one is checked again.
    bool openCurrent() {
        if (file)
            return true;
        file = std::make_unique<QFile>();
        return LocalFiles::openRegular(paths.at(index), *file) == LocalFiles::Opened::Yes && file->size() == files.at(index).size;
    }

    std::optional<QByteArray> nextBytes(qsizetype most) {
        QByteArray data;
        while (data.size() < most && index < files.size()) {
            if (!openCurrent())
                return std::nullopt;
            const qint64 left = files.at(index).size - file->pos();
            const QByteArray found = file->read(std::min<qint64>(left, most - data.size()));
            if (left > 0 && found.isEmpty())
                return std::nullopt; // It became shorter.
            data += found;
            if (found.size() == left) {
                file.reset();
                ++index;
            }
        }
        return data;
    }
};

FilesReader::FilesReader(const QStringList &paths, QObject *parent) : QObject(parent), m_state(std::make_shared<State>()) {
    m_state->reader = this;
    m_state->paths = paths;
    m_limit.setSingleShot(true);
    m_limit.setInterval(AnswerLimitMs);
    connect(&m_limit, &QTimer::timeout, this, [this] { emit failed(Unreadable); });
}

FilesReader::~FilesReader() {
    const std::lock_guard lock(m_state->mutex);
    m_state->reader = nullptr;
}

template <typename Work>
void FilesReader::start(Work work) {
    m_limit.start();
    std::thread([state = m_state, work] { work(*state); }).detach();
}

void FilesReader::open() {
    start([](State &state) { state.look(); });
}

void FilesReader::readNext(qsizetype most) {
    start([most](State &state) {
        if (const std::optional<QByteArray> data = state.nextBytes(most))
            state.answer([data = *data](FilesReader &reader) { emit reader.read(data); });
        else
            state.fail(Unreadable);
    });
}
