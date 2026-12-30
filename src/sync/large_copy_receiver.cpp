#include "large_copy_receiver.h"

#include <QCborArray>
#include <QCoreApplication>
#include <QPointer>
#include <QThreadPool>
#include <utility>

#include "message_names.h"
#include "received_files.h"

using namespace MessageNames;

namespace {

QList<AnnouncedFile> filesIn(const QCborMap &message) {
    const QCborArray list = message.value(Files).toArray();
    QList<AnnouncedFile> files;
    for (const QCborValue &file : list)
        files << AnnouncedFile{file.toMap().value(Name).toString(), file.toMap().value(Size).toInteger(-1)};
    return files;
}

// The sizes themselves are checked where the files are made.
bool isSumOf(const QList<AnnouncedFile> &files, qint64 size) {
    qint64 sum = 0;
    for (const AnnouncedFile &file : files)
        if (qAddOverflow(sum, file.size, &sum))
            return false;
    return sum == size;
}

} // namespace

LargeCopyReceiver::LargeCopyReceiver(ReceivedFiles &store, const Send &send, QObject *parent)
    : QObject(parent), m_store(store), m_send(send) {}

LargeCopyReceiver::~LargeCopyReceiver() = default;

void LargeCopyReceiver::answer(QLatin1StringView type, qint64 sequence) {
    QCborMap message = messageOf(type);
    message.insert(Sequence, sequence);
    m_send(message);
}

void LargeCopyReceiver::announced(const QCborMap &message, bool mayTake, bool isFromFriend) {
    m_arriving.reset(); // The other side sends one at a time.
    auto arriving = std::make_unique<Arriving>();
    arriving->sequence = message.value(Sequence).toInteger();
    arriving->left = message.value(Size).toInteger(-1);
    const QString kind = message.value(Kind).toString();
    bool isUsable = false;
    if (mayTake && kind == Image) {
        isUsable = arriving->left > 0 && arriving->left <= ClipImage::MaxBytes;
    } else if (mayTake && kind == Files) {
        const QList<AnnouncedFile> files = filesIn(message);
        if (isSumOf(files, arriving->left))
            arriving->files = m_store.begin(files, isFromFriend);
        isUsable = arriving->files != nullptr;
    }
    if (!isUsable) {
        answer(Refuse, arriving->sequence);
        return;
    }
    m_arriving = std::move(arriving);
    m_late = message.value(Late).toBool();
    if (m_arriving->left == 0)
        finish(); // Empty files.
    else
        answer(Next, m_arriving->sequence);
}

bool LargeCopyReceiver::isCurrent(const QCborMap &message) const {
    return m_arriving && message.value(Sequence).toInteger() == m_arriving->sequence;
}

bool LargeCopyReceiver::partArrived(const QCborMap &message) {
    if (!isCurrent(message))
        return true; // It was on its way when this side stopped.
    const QByteArray data = message.value(Value).toByteArray();
    if (data.isEmpty() || data.size() > m_arriving->left) {
        m_arriving.reset();
        return false;
    }
    m_arriving->left -= data.size();
    if (!m_arriving->files) {
        m_arriving->image += data;
    } else if (!m_arriving->files->write(data)) {
        refuse();
        return true;
    }
    if (m_arriving->left == 0)
        finish();
    else
        answer(Next, m_arriving->sequence);
    return true;
}

void LargeCopyReceiver::refuse() {
    const qint64 sequence = m_arriving->sequence;
    m_arriving.reset();
    answer(Refuse, sequence);
}

void LargeCopyReceiver::finish() {
    if (!m_arriving->files) {
        const auto arrived = std::exchange(m_arriving, nullptr);
        answer(Confirm, arrived->sequence);
        checkImage(arrived->image);
        return;
    }
    const std::optional<ClipFiles> files = m_store.finish(*m_arriving->files);
    if (!files) {
        refuse();
        return;
    }
    const auto arrived = std::exchange(m_arriving, nullptr);
    answer(Confirm, arrived->sequence);
    emit filesArrived(*files, m_late);
}

// Decoding takes a while, so that happens elsewhere.
void LargeCopyReceiver::checkImage(const QByteArray &png) {
    const auto check = std::make_shared<Check>();
    check->late = m_late;
    m_checks << check;
    QThreadPool::globalInstance()->start([png, check, guard = QPointer(this), app = QCoreApplication::instance()] {
        const std::optional<ClipImage> image = ClipImage::check(png);
        // Through the app: this object may be gone by now.
        QMetaObject::invokeMethod(app, [guard, image, check] {
            check->image = image;
            check->isDone = true;
            if (guard)
                guard->reportChecked();
        });
    });
}

// A small image can be ready before a large one that came first.
void LargeCopyReceiver::reportChecked() {
    while (!m_checks.isEmpty() && m_checks.constFirst()->isDone) {
        const std::shared_ptr<Check> check = m_checks.takeFirst();
        if (check->image)
            emit imageArrived(*check->image, check->late);
    }
}

void LargeCopyReceiver::stopped(const QCborMap &message) {
    if (isCurrent(message))
        m_arriving.reset();
}

void LargeCopyReceiver::connectionLost() {
    m_arriving.reset();
}

void LargeCopyReceiver::forget() {
    m_arriving.reset();
    m_checks.clear();
}

void LargeCopyReceiver::overtake() {
    m_late = true;
    for (const std::shared_ptr<Check> &check : std::as_const(m_checks))
        check->late = true;
}
