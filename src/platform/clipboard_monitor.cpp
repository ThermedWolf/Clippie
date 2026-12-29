#include "clipboard_monitor.h"

#include <algorithm>

#ifdef CLIPPIE_LINUX_DESKTOP
// Wayland only tells the focused window about the clipboard. KDE's wrapper uses
// the data-control protocol, which works in the background, and falls back to
// QClipboard elsewhere.
#include <KSystemClipboard>
#else
#include <QClipboard>
#include <QGuiApplication>
#endif
#ifdef Q_OS_WIN
#include "windows_input.h"
#endif

namespace {

// Apps publish the final selection just after the mouse button is released.
constexpr int SelectionSettleMs = 150;
constexpr int CopyLimitMs = 1000;
// The app is only asked once the user lets go of the keys. A little longer than paster.js
// waits for that.
constexpr int CopyByAppLimitMs = 11000;

// Set by KeePassXC, Bitwarden, 1Password and others on copied passwords.
constexpr auto PasswordHintFormat = "x-kde-passwordManagerHint";
// The same on Windows, where private browser windows set them too.
constexpr auto ExcludedFormat = "application/x-qt-windows-mime;value=\"ExcludeClipboardContentFromMonitorProcessing\"";
constexpr auto HistoryAllowedFormat = "application/x-qt-windows-mime;value=\"CanIncludeInClipboardHistory\"";

bool isPrivate(const QMimeData &data) {
    if (data.data(PasswordHintFormat) == "secret" || data.hasFormat(ExcludedFormat))
        return true;
    if (!data.hasFormat(HistoryAllowedFormat))
        return false;
    // A mark that cannot be read, because another program has the clipboard open,
    // counts as private too.
    const QByteArray allowed = data.data(HistoryAllowedFormat);
    return allowed.count('\0') == allowed.size();
}

std::optional<QString> textIn(const QMimeData &data) {
    // Qt describes copied files as text, but they are not.
    if (!data.hasText() || (data.hasUrls() && !data.hasFormat(QStringLiteral("text/plain"))))
        return std::nullopt;
    const QString text = data.text();
    if (text.size() > ClipboardMonitor::MaxTextLength || text.trimmed().isEmpty())
        return std::nullopt;
    return text;
}

auto *systemClipboard() {
#ifdef CLIPPIE_LINUX_DESKTOP
    return KSystemClipboard::instance();
#else
    return QGuiApplication::clipboard();
#endif
}

} // namespace

ClipboardMonitor::ClipboardMonitor(QObject *parent, int privateTextMs, int placedTextMs)
    : QObject(parent), m_placedTextMs(placedTextMs) {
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
    m_forgetPrivate.setSingleShot(true);
    m_forgetPrivate.setInterval(privateTextMs);
    connect(&m_forgetPrivate, &QTimer::timeout, this, [this] {
        m_privateText.clear();
        systemClipboard()->clear(QClipboard::Clipboard);
    });
    m_copyRequested.setSingleShot(true);
}

// Windows keeps what an app copied after that app ends.
ClipboardMonitor::~ClipboardMonitor() {
    if (m_forgetPrivate.isActive())
        systemClipboard()->clear(QClipboard::Clipboard);
}

void ClipboardMonitor::setPaused(bool paused) {
    if (m_paused == paused)
        return;
    m_paused = paused;
    emit pausedChanged();
}

void ClipboardMonitor::setText(const QString &text) {
    m_placedTexts.clear();
    place(text);
}

void ClipboardMonitor::setTextWithoutSaving(const QString &text) {
    m_placedTexts.removeIf([](const PlacedText &placed) { return placed.limit.hasExpired(); });
    m_placedTexts.append({text, QDeadlineTimer(m_placedTextMs)});
    place(text);
}

void ClipboardMonitor::place(const QString &text) {
    auto *data = new QMimeData;
    data->setText(text);
    systemClipboard()->setMimeData(data, QClipboard::Clipboard);
}

// The system can report one text several times, and a clipboard keeper may put it back
// as if it were copied again. Sharing that would send it around without end.
bool ClipboardMonitor::wasJustPlaced(const QString &text) const {
    return std::any_of(m_placedTexts.begin(), m_placedTexts.end(), [&](const PlacedText &placed) {
        return !placed.limit.hasExpired() && isSameText(placed.text, text);
    });
}

void ClipboardMonitor::setPrivateText(const QString &text) {
    m_privateText = text;
    m_forgetPrivate.start();
    auto *data = new QMimeData;
    data->setText(text);
#ifdef Q_OS_WIN
    data->setData(ExcludedFormat, QByteArray(1, '\0'));
    data->setData(HistoryAllowedFormat, QByteArray(sizeof(DWORD), '\0'));
#else
    data->setData(PasswordHintFormat, "secret");
#endif
    systemClipboard()->setMimeData(data, QClipboard::Clipboard);
}

void ClipboardMonitor::beginSelection() {
    m_selectionSettle.stop();
    m_selectionChanged = false;
}

void ClipboardMonitor::finishSelection(const QRect &area, bool keysHeld) {
    m_selectionArea = area;
    m_selectionAsked = keysHeld;
    m_selectionSettle.start();
}

void ClipboardMonitor::expectCopyByApp() {
    m_copyRequested.start(CopyByAppLimitMs);
}

void ClipboardMonitor::copySelection() {
#ifdef Q_OS_WIN
    // Without a selection the clipboard does not change and nothing follows.
    using WindowsInput::CopyKeys;
    if (WindowsInput::copySelection(WindowsInput::activeApp(), m_selectionAsked ? CopyKeys::Usual : CopyKeys::Harmless))
        m_copyRequested.start(CopyLimitMs);
#else
    // Without a new selection the drag did something else, such as moving a slider.
    if (!m_selectionChanged)
        return;
    const QMimeData *data = systemClipboard()->mimeData(QClipboard::Selection);
    if (!data || data->formats().isEmpty()) {
        emit selectionVanished();
        return;
    }
    const auto text = textToKeep(data);
    if (!text)
        return;
    setText(*text);
    emit selectionCopied(*text, m_selectionArea);
#endif
}

std::optional<QString> ClipboardMonitor::textToKeep(const QMimeData *data) {
    if (!data)
        return std::nullopt;
    // The mark is looked for last: a clipboard that was busy may hide it at first.
    const auto text = textIn(*data);
    return text && !isPrivate(*data) ? text : std::nullopt;
}

bool ClipboardMonitor::isSameText(QString placed, QString text) {
    const QLatin1StringView windowsBreak("\r\n"), lineBreak("\n");
    return placed.replace(windowsBreak, lineBreak) == text.replace(windowsBreak, lineBreak);
}

void ClipboardMonitor::readClipboard() {
    const bool dragged = m_copyRequested.isActive();
    // A password placed here still has to be followed, or it could stay forever.
    if (m_paused && !dragged && !m_forgetPrivate.isActive())
        return;
    const QMimeData *data = systemClipboard()->mimeData(QClipboard::Clipboard);
    if (data && isPrivate(*data)) {
        m_copyRequested.stop();
        privateTextFound(*data);
        return;
    }
    stopForgetting();
    const auto text = textToKeep(data);
    // Also while a dragged copy is awaited: a text from another device can come first.
    if (!text || wasJustPlaced(*text))
        return;
    m_copyRequested.stop();
    if (dragged)
        emit selectionCopied(*text, m_selectionArea);
    if (m_paused)
        return;
    m_placedTexts.clear();
    emit textCopied(*text);
}

void ClipboardMonitor::privateTextFound(const QMimeData &data) {
    const bool placedHere = m_forgetPrivate.isActive();
    if (!placedHere && !m_reportsPrivate)
        return;
    const auto text = textIn(data);
    // Not sent back, however often the system reports it. When it cannot be read,
    // it is still cleared later: better too much than a password left behind.
    if (placedHere && (!text || isSameText(m_privateText, *text)))
        return;
    stopForgetting();
    if (text && m_reportsPrivate && !m_paused)
        emit privateTextCopied(*text);
}

// Something else is on the clipboard now, and that must not be cleared.
void ClipboardMonitor::stopForgetting() {
    m_forgetPrivate.stop();
    m_privateText.clear();
}
