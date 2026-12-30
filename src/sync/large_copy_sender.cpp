#include "large_copy_sender.h"

#include <QCborArray>
#include <algorithm>
#include <utility>

#include "files_reader.h"
#include "message_names.h"

using namespace MessageNames;

namespace {

// An image that ends the connection each time must not keep doing that.
constexpr int MostAttempts = 3;

} // namespace

LargeCopySender::LargeCopySender(const Link &link, QObject *parent) : QObject(parent), m_link(link) {}

void LargeCopySender::addImage(const QByteArray &png) {
    m_waiting.removeIf([&](const LargeCopy &copy) { return copy.png == png; });
    add({.png = png});
}

void LargeCopySender::addFiles(const QStringList &paths) {
    if (m_ready)
        add({.files = paths});
}

void LargeCopySender::add(LargeCopy copy) {
    copy.late = !m_ready;
    m_waiting << copy;
    limitWaiting();
    sendNext();
}

void LargeCopySender::limitWaiting() {
    qsizetype bytes = 0;
    for (const LargeCopy &copy : std::as_const(m_waiting))
        bytes += copy.png.size();
    while (m_waiting.size() > MostWaiting || (bytes > MostWaitingBytes && m_waiting.size() > 1))
        bytes -= m_waiting.takeFirst().png.size();
}

void LargeCopySender::setReady() {
    m_ready = true;
    sendNext();
}

void LargeCopySender::setAway() {
    m_ready = false;
    m_awaitsAnswer = false;
    const std::optional<LargeCopy> current = std::exchange(m_current, std::nullopt);
    finishCurrent();
    const bool givesUp = current && current->isImage() && current->attempts >= MostAttempts;
    if (current && current->isImage() && !givesUp)
        m_waiting.prepend(*current);
    const bool hadFiles = m_waiting.removeIf([](const LargeCopy &copy) { return !copy.isImage(); }) > 0;
    for (LargeCopy &copy : m_waiting)
        copy.late = true;
    if (givesUp)
        emit notSent(NotArrived, true);
    if (hadFiles || (current && !current->isImage()))
        emit notSent(NotArrived, false);
}

void LargeCopySender::forget() {
    m_waiting.clear();
    stopCurrent();
}

void LargeCopySender::forgetFiles() {
    m_waiting.removeIf([](const LargeCopy &copy) { return !copy.isImage(); });
    if (m_current && !m_current->isImage())
        stopCurrent();
}

void LargeCopySender::overtake() {
    for (LargeCopy &copy : m_waiting)
        copy.late = true;
    if (m_current) // Its files may still be opening, before it is announced.
        m_current->late = true;
}

void LargeCopySender::stopCurrent() {
    if (!m_current)
        return;
    if (m_ready)
        m_link.send(messageOfCurrent(Stop));
    finishCurrent();
    sendNext();
}

void LargeCopySender::finishCurrent() {
    m_current.reset();
    if (m_reader)
        std::exchange(m_reader, nullptr)->deleteLater();
    if (std::exchange(m_awaitsAnswer, false))
        emit answered();
}

void LargeCopySender::dropCurrent(Problem problem) {
    const bool wasImage = m_current && m_current->isImage();
    finishCurrent();
    emit notSent(problem, wasImage);
    sendNext();
}

void LargeCopySender::sendNext() {
    if (!m_ready || m_current || m_waiting.isEmpty())
        return;
    m_current = m_waiting.takeFirst();
    ++m_current->attempts;
    m_sequence = m_link.nextSequence();
    m_sent = 0;
    if (m_current->isImage()) {
        announce({});
        return;
    }
    m_reader = new FilesReader(m_current->files, this);
    // A reader that was replaced can still have an answer on its way.
    const auto isCurrent = [this, reader = m_reader] { return m_reader == reader; };
    connect(m_reader, &FilesReader::opened, this, [this, isCurrent](const QList<AnnouncedFile> &files) {
        if (isCurrent())
            announce(files);
    });
    connect(m_reader, &FilesReader::read, this, [this, isCurrent](const QByteArray &data) {
        if (!isCurrent())
            return;
        QCborMap part = messageOfCurrent(Part);
        part.insert(Value, data);
        m_sent += data.size();
        ask(part);
    });
    connect(m_reader, &FilesReader::failed, this, [this, isCurrent](FilesReader::Problem problem) {
        if (!isCurrent())
            return;
        m_link.send(messageOfCurrent(Stop));
        dropCurrent(problem == FilesReader::NotAllowed ? NotAllowed : NotArrived);
    });
    m_reader->open();
}

QCborMap LargeCopySender::messageOfCurrent(QLatin1StringView type) const {
    QCborMap message = messageOf(type);
    message.insert(Sequence, m_sequence);
    return message;
}

void LargeCopySender::announce(const QList<AnnouncedFile> &files) {
    QCborArray list;
    m_size = m_current->png.size();
    for (const AnnouncedFile &file : files) {
        list << QCborMap{{Name, file.name}, {Size, file.size}};
        m_size += file.size;
    }
    QCborMap message = messageOfCurrent(Large);
    message.insert(Kind, m_current->isImage() ? Image : Files);
    message.insert(Size, m_size);
    message.insert(Late, m_current->late);
    if (!list.isEmpty())
        message.insert(Files, list);
    ask(message);
}

void LargeCopySender::ask(const QCborMap &message) {
    m_link.send(message);
    m_awaitsAnswer = true;
    emit answerAwaited();
}

void LargeCopySender::sendPart() {
    if (m_reader) {
        m_reader->readNext(PartBytes);
        return;
    }
    QCborMap part = messageOfCurrent(Part);
    const QByteArray data = m_current->png.mid(m_sent, PartBytes);
    part.insert(Value, data);
    m_sent += data.size();
    ask(part);
}

void LargeCopySender::handle(const QCborMap &message) {
    if (!m_current || !m_awaitsAnswer || message.value(Sequence).toInteger() != m_sequence)
        return;
    const QString type = message.value(Type).toString();
    if (type == Next) {
        if (m_sent == m_size) { // It wants more than there is.
            dropCurrent(NotArrived);
            return;
        }
        m_awaitsAnswer = false;
        emit answered();
        sendPart();
    } else if (type == Confirm) {
        finishCurrent();
        sendNext();
    } else if (type == Refuse) {
        dropCurrent(NotArrived);
    }
}
