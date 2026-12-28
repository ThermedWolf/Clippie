#include "text_paster.h"

#include <algorithm>

namespace {
constexpr int SlowestDelayMs = 12;
constexpr int LongestTypingMs = 700;
} // namespace

TextPaster::TextPaster(ClipboardMonitor &clipboard, QObject *parent) : QObject(parent), m_clipboard(clipboard) {}

void TextPaster::paste(const QString &text) {
    if (text.isEmpty())
        return;
    m_queue.enqueue(text);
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
    const QString text = m_queue.dequeue();
    m_busy = true;
    emit busyChanged();
    deliver(text);
}

void TextPaster::finish(const char *problem) {
    if (m_problem != problem) {
        m_problem = problem;
        emit problemChanged();
    }
    if (!m_queue.isEmpty()) {
        startNext();
        return;
    }
    m_busy = false;
    emit busyChanged();
}
