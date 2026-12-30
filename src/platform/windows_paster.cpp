#include "windows_paster.h"


namespace {
// The app has to see the shortcut keys go up before any letter arrives.
constexpr int KeySettleMs = 20;
constexpr int ClipboardSettleMs = 40;
} // namespace

WindowsPaster::WindowsPaster(ClipboardMonitor &clipboard, QObject *parent) : TextPaster(clipboard, parent) {
    m_typing.setTimerType(Qt::PreciseTimer);
    connect(&m_typing, &QTimer::timeout, this, &WindowsPaster::typeNext);
}

void WindowsPaster::deliver(const QString &text) {
    WindowsInput::releaseModifiers();
    QTimer::singleShot(KeySettleMs, this, [this, text] { deliverTo(WindowsInput::activeApp(), text); });
}

void WindowsPaster::deliverTo(const WindowsInput::ActiveApp &app, const QString &text) {
    using Kind = WindowsInput::ActiveApp::Kind;
    if (app.kind == Kind::None) {
        // Nowhere to paste: leave it on the clipboard for the user.
        placeOnClipboard(text);
        finish();
    } else if (app.kind == Kind::Ordinary && !app.outOfReach && typingAnimated() && isOneShortLine(text)) {
        m_target = app.window;
        m_untyped = text;
        m_typing.start(typingDelay(text.size()));
    } else {
        pasteThroughClipboard(app, text);
    }
}

void WindowsPaster::typeNext() {
    // The rest must not land in a window the user switched to.
    if (GetForegroundWindow() != m_target) {
        m_typing.stop();
        finish(QT_TR_NOOP("The text could not be typed completely."));
        return;
    }
    // Characters such as emoji take two units, which belong together.
    const int units = m_untyped.at(0).isHighSurrogate() && m_untyped.size() > 1 ? 2 : 1;
    WindowsInput::Sequence sequence;
    for (int i = 0; i < units; ++i)
        sequence.character(m_untyped.at(i));
    const bool sent = sequence.send();
    m_untyped.remove(0, units);
    if (sent && !m_untyped.isEmpty())
        return;
    m_typing.stop();
    finish(sent ? nullptr : QT_TR_NOOP("The text could not be typed completely."));
}

void WindowsPaster::pasteThroughClipboard(const WindowsInput::ActiveApp &app, const QString &text) {
    using Kind = WindowsInput::ActiveApp::Kind;
    if (!placeOnClipboard(text, app.kind == Kind::Ordinary ? Target::App : Target::Terminal))
        return;
    QTimer::singleShot(ClipboardSettleMs, this, [this, app] {
        const bool pasted = GetForegroundWindow() == app.window && WindowsInput::pasteClipboard(app);
        finish(pasted ? nullptr : QT_TR_NOOP("The copy could not be pasted. It is on your clipboard."));
    });
}
