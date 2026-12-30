#include "clipboard_monitor.h"

#include <algorithm>

#include <QImage>
#include <QMimeData>

#include "system_clipboard.h"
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

} // namespace

ClipboardMonitor::ClipboardMonitor(QObject *parent, int privateTextMs, int placedTextMs)
    : QObject(parent), m_reader(ClipboardReader::create()), m_placedTextMs(placedTextMs) {
    connect(m_reader.get(), &ClipboardReader::changed, this, [this](QClipboard::Mode mode) {
        if (mode == QClipboard::Clipboard)
            readClipboard();
        else if (mode == QClipboard::Selection)
            m_selectionChanged = true;
    });
    connect(m_reader.get(), &ClipboardReader::found, this, [this](QClipboard::Mode mode, const FoundCopy &copy) {
        if (mode == QClipboard::Clipboard)
            copyFound(copy);
        else if (mode == QClipboard::Selection)
            selectionFound(copy);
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
    m_placed.clear();
    place(text);
}

void ClipboardMonitor::setTextWithoutSaving(const QString &text) {
    rememberPlaced({.text = text});
    place(text);
}

void ClipboardMonitor::setImage(const QByteArray &png) {
    stopForgetting();
    rememberPlaced({.image = png});
    auto *data = new QMimeData;
    data->setData(CopyReader::OursFormat, "1");
#ifdef Q_OS_WIN
    // Few apps there read a PNG; Qt also offers these as plain pixels.
    data->setImageData(QImage::fromData(png, "png"));
#else
    data->setData(CopyReader::ImageFormat, png);
#endif
    systemClipboard()->setMimeData(data, QClipboard::Clipboard);
}

void ClipboardMonitor::setFiles(const ClipFiles &files) {
    stopForgetting();
    rememberPlaced({.text = files.asText(), .files = files.paths});
    auto *data = new QMimeData;
    data->setData(CopyReader::OursFormat, "1");
    data->setUrls(files.urls());
    data->setText(files.asText());
#ifdef Q_OS_WIN
    const DWORD copy = 1; // And not move them, or make links.
    data->setData(CopyReader::DropEffectFormat, QByteArray(reinterpret_cast<const char *>(&copy), sizeof copy));
#else
    data->setData(CopyReader::GnomeFilesFormat, "copy\n" + files.toUriList());
#endif
    systemClipboard()->setMimeData(data, QClipboard::Clipboard);
}

void ClipboardMonitor::rememberPlaced(Placed placed) {
    m_placed.removeIf([](const Placed &earlier) { return earlier.limit.hasExpired(); });
    placed.limit.setRemainingTime(m_placedTextMs);
    m_placed.append(placed);
}

void ClipboardMonitor::place(const QString &text) {
    auto *data = new QMimeData;
    data->setText(text);
    systemClipboard()->setMimeData(data, QClipboard::Clipboard);
}

// The system can report one copy several times, and a clipboard keeper may put it back
// as if it were copied again. Sharing that would send it around without end.
bool ClipboardMonitor::wasJustPlaced(const FoundCopy &copy) const {
    return std::any_of(m_placed.begin(), m_placed.end(), [&](const Placed &placed) {
        if (placed.limit.hasExpired())
            return false;
        if (copy.files)
            return placed.files == copy.files->paths;
        return copy.text ? !placed.text.isEmpty() && isSameText(placed.text, *copy.text)
                         : copy.image && placed.image == copy.image->png;
    });
}

void ClipboardMonitor::setPrivateText(const QString &text) {
    m_privateText = text;
    m_forgetPrivate.start();
    auto *data = new QMimeData;
    data->setText(text);
#ifdef Q_OS_WIN
    data->setData(CopyReader::ExcludedFormat, QByteArray(1, '\0'));
    data->setData(CopyReader::HistoryAllowedFormat, QByteArray(sizeof(DWORD), '\0'));
#else
    data->setData(CopyReader::PasswordHintFormat, "secret");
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
    if (m_selectionChanged)
        m_reader->read(QClipboard::Selection, {});
#endif
}

void ClipboardMonitor::selectionFound(const FoundCopy &copy) {
    if (copy.isEmpty)
        emit selectionVanished();
    if (!copy.text)
        return;
    setText(*copy.text);
    emit selectionCopied(*copy.text, m_selectionArea);
}

bool ClipboardMonitor::isSameText(QString placed, QString text) {
    const QLatin1StringView windowsBreak("\r\n"), lineBreak("\n");
    return placed.replace(windowsBreak, lineBreak) == text.replace(windowsBreak, lineBreak);
}

void ClipboardMonitor::readClipboard() {
    // A password placed here still has to be followed, or it could stay forever.
    if (m_paused && !m_copyRequested.isActive() && !m_forgetPrivate.isActive())
        return;
    m_reader->read(QClipboard::Clipboard, {.privateText = m_reportsPrivate || m_forgetPrivate.isActive(), .image = !m_paused, .files = !m_paused});
}

void ClipboardMonitor::copyFound(const FoundCopy &copy) {
    if (copy.isPrivate) {
        m_copyRequested.stop();
        privateTextFound(copy.text);
        return;
    }
    stopForgetting();
    // Also while a dragged copy is awaited: a text from another device can come first.
    if (copy.isOurs || wasJustPlaced(copy))
        return;
    if (copy.text)
        newTextFound(*copy.text);
    else if (m_paused)
        return;
    else if (copy.files) {
        m_placed.clear();
        emit filesCopied(*copy.files);
    } else if (copy.refusedImage)
        emit imageRefused();
    else if (copy.image) {
        m_placed.clear();
        emit imageCopied(*copy.image);
    }
}

void ClipboardMonitor::newTextFound(const QString &text) {
    const bool dragged = m_copyRequested.isActive();
    m_copyRequested.stop();
    if (dragged)
        emit selectionCopied(text, m_selectionArea);
    if (m_paused)
        return;
    m_placed.clear();
    emit textCopied(text);
}

void ClipboardMonitor::privateTextFound(const std::optional<QString> &text) {
    const bool placedHere = m_forgetPrivate.isActive();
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
