#include "clipboard_monitor.h"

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
    });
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

std::optional<QString> ClipboardMonitor::textToKeep(const QMimeData *data) {
    if (!data || !data->hasText() || data->data(PasswordHintFormat) == "secret")
        return std::nullopt;
    const QString text = data->text();
    if (text.size() > MaxTextLength || text.trimmed().isEmpty())
        return std::nullopt;
    return text;
}

void ClipboardMonitor::readClipboard() {
    if (m_paused)
        return;
    if (const auto text = textToKeep(systemClipboard()->mimeData(QClipboard::Clipboard)))
        emit textCopied(*text);
}
