#include "clipboard_monitor.h"

#include <utility>

#ifdef CLIPPIE_LINUX_DESKTOP
// Wayland only tells the focused window about the clipboard. KDE's wrapper uses
// the data-control protocol, which works in the background, and falls back to
// QClipboard elsewhere.
#include <KSystemClipboard>
#else
#include <QClipboard>
#include <QGuiApplication>
#endif

namespace {

// Apps publish the final selection just after the mouse button is released.
constexpr int SelectionSettleMs = 150;

// Set by KeePassXC, Bitwarden, 1Password and others on copied passwords.
constexpr auto PasswordHintFormat = "x-kde-passwordManagerHint";

auto *systemClipboard() {
#ifdef CLIPPIE_LINUX_DESKTOP
    return KSystemClipboard::instance();
#else
    return QGuiApplication::clipboard();
#endif
}

} // namespace

ClipboardMonitor::ClipboardMonitor(QObject *parent) : QObject(parent) {
    auto *clipboard = systemClipboard();
    connect(clipboard, &std::remove_pointer_t<decltype(clipboard)>::changed, this, [this](QClipboard::Mode mode) {
        if (mode == QClipboard::Clipboard)
            readClipboard();
        else if (mode == QClipboard::Selection)
            m_selectionChanged = true;
    });
    m_selectionSettle.setSingleShot(true);
    m_selectionSettle.setInterval(SelectionSettleMs);
    connect(&m_selectionSettle, &QTimer::timeout, this, &ClipboardMonitor::copySelection);
}

void ClipboardMonitor::setPaused(bool paused) {
    if (m_paused == paused)
        return;
    m_paused = paused;
    emit pausedChanged();
}

void ClipboardMonitor::setText(const QString &text) {
    auto *data = new QMimeData;
    data->setText(text);
    systemClipboard()->setMimeData(data, QClipboard::Clipboard);
}

void ClipboardMonitor::setTextWithoutSaving(const QString &text) {
    m_textNotToSave = text;
    setText(text);
}

void ClipboardMonitor::beginSelection() {
    m_selectionSettle.stop();
    m_selectionChanged = false;
}

void ClipboardMonitor::finishSelection(const QRect &area) {
    m_selectionArea = area;
    m_selectionSettle.start();
}

void ClipboardMonitor::copySelection() {
    // Without a new selection the drag did something else, such as moving a slider.
    if (!m_selectionChanged)
        return;
    const auto text = textToKeep(systemClipboard()->mimeData(QClipboard::Selection));
    if (!text)
        return;
    setText(*text);
    emit selectionCopied(*text, m_selectionArea);
}

std::optional<QString> ClipboardMonitor::textToKeep(const QMimeData *data) {
    if (!data || !data->hasText() || data->data(PasswordHintFormat) == "secret")
        return std::nullopt;
    const QString text = data->text();
    if (text.size() > MaxTextLength || text.trimmed().isEmpty())
        return std::nullopt;
    return text;
}

void ClipboardMonitor::readClipboard() {
    const auto notToSave = std::exchange(m_textNotToSave, std::nullopt);
    if (m_paused)
        return;
    const auto text = textToKeep(systemClipboard()->mimeData(QClipboard::Clipboard));
    if (text && text != notToSave)
        emit textCopied(*text);
}
