#include "text_paster.h"

#include <algorithm>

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

void TextPaster::placeOnClipboard(const QString &text) {
    if (!m_current.image.isEmpty())
        m_clipboard.setImage(m_current.image);
    else if (m_current.isPrivate)
        m_clipboard.setPrivateText(text);
    else
        m_clipboard.setTextWithoutSaving(text);
}

void TextPaster::enqueue(const Paste &paste) {
    if (paste.text.isEmpty() && paste.image.isEmpty())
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
    deliver(m_current.text);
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
    m_current = {}; // No password stays behind here.
    m_busy = false;
    emit busyChanged();
}
