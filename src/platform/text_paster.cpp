#include "text_paster.h"

#include <QSet>
#include <algorithm>
#include <utility>

#include "clipboard_monitor.h"

namespace {
constexpr int SlowestDelayMs = 12;
constexpr int LongestTypingMs = 700;
} // namespace

TextPaster::TextPaster(ClipboardMonitor &clipboard, QObject *parent) : QObject(parent), m_clipboard(clipboard) {}

void TextPaster::paste(const QString &text) {
    enqueue({.text = text});
}

void TextPaster::pastePrivate(const QString &text) {
    enqueue({.text = text, .isPrivate = true});
}

void TextPaster::pasteImage(const QByteArray &png) {
    enqueue({.text = {}, .image = png});
}

void TextPaster::pasteFiles(const ClipFiles &files) {
    enqueue({.text = {}, .files = files});
}

bool TextPaster::placeOnClipboard(const QString &text, Target target) {
    // A terminal takes only text, and there each line would be a command.
    if (m_current.files && target == Target::Terminal) {
        const std::optional<QString> line = m_current.files->forTerminal();
        if (!line) {
            finish(QT_TR_NOOP("Nothing was pasted: a file has a name that could run a command in a terminal."));
            return false;
        }
        m_clipboard.setTextWithoutSaving(*line);
    } else if (m_current.files)
        m_clipboard.setFiles(*m_current.files);
    else if (!m_current.image.isEmpty())
        m_clipboard.setImage(m_current.image);
    else if (m_current.isPrivate)
        m_clipboard.setPrivateText(text);
    else
        m_clipboard.setTextWithoutSaving(text);
    return true;
}

void TextPaster::enqueue(const Paste &paste) {
    if (paste.text.isEmpty() && paste.image.isEmpty() && !paste.files)
        return;
    m_queue.enqueue(paste);
    if (!m_busy)
        startNext();
}

bool TextPaster::isOneShortLine(const QString &text) {
    return text.size() <= MaxTypedLength && std::none_of(text.begin(), text.end(), [](QChar c) {
               return c.category() == QChar::Other_Control || c == QChar::LineSeparator || c == QChar::ParagraphSeparator;
           });
}

int TextPaster::typingDelay(qsizetype length) {
    return int(std::clamp<qsizetype>(LongestTypingMs / std::max<qsizetype>(length, 1), 1, SlowestDelayMs));
}

void TextPaster::startNext() {
    m_current = m_queue.dequeue();
    m_busy = true;
    emit busyChanged();
    if (m_current.files)
        LocalFiles::lookLater(m_current.files->paths, this, [this](const LocalFiles::Look &look) { deliverFiles(look); });
    else
        deliver(m_current.text);
}

void TextPaster::deliverFiles(const LocalFiles::Look &look) {
    QStringList &paths = m_current.files->paths;
    if (!look.gone.isEmpty()) {
        const QSet<QString> gone(look.gone.begin(), look.gone.end());
        paths.removeIf([&gone](const QString &path) { return gone.contains(path); });
        m_remark = QT_TR_NOOP("Some of those files were moved or deleted. Only the others were pasted.");
    }
    if (paths.isEmpty())
        finish(QT_TR_NOOP("Nothing was pasted: the files were moved or deleted."));
    else
        deliver({});
}

void TextPaster::finish(const char *problem) {
    const char *remark = std::exchange(m_remark, nullptr);
    if (!problem)
        problem = remark;
    if (m_problem != problem) {
        m_problem = problem;
        emit problemChanged();
    }
    if (!m_queue.isEmpty()) {
        startNext();
        return;
    }
    m_current = {}; // No password stays behind here.
    m_busy = false;
    emit busyChanged();
}
