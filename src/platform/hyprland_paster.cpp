#include "hyprland_paster.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <algorithm>

#include "clipboard_monitor.h"
#include "hyprctl.h"

namespace {

constexpr int TypingLimitMs = 5000;
// Lets the compositor see the new clipboard before the app is told to paste it.
constexpr int ClipboardSettleMs = 40;

// Releasing the key a moment later avoids Hyprland leaving it stuck down.
constexpr auto PasteScript = R"(local key = { mods = "%1", key = "V", state = "down" }
hl.dispatch(hl.dsp.send_key_state(key))
hl.timer(function()
  key.state = "up"
  hl.dispatch(hl.dsp.send_key_state(key))
end, { timeout = 50, type = "oneshot" }))";

bool isTerminal(const QJsonObject &window) {
    // Omarchy tags every terminal; tags added by a rule end in "*".
    const QJsonArray tags = window.value("tags").toArray();
    if (tags.contains(QStringLiteral("terminal")) || tags.contains(QStringLiteral("terminal*")))
        return true;
    static const QStringList names{"foot", "kitty", "alacritty", "ghostty", "wezterm", "konsole", "terminal", "xterm", "ptyxis"};
    const QString windowClass = window.value("class").toString();
    return std::any_of(names.begin(), names.end(), [&](const QString &name) {
        return windowClass.contains(name, Qt::CaseInsensitive);
    });
}

} // namespace

HyprlandPaster::HyprlandPaster(ClipboardMonitor &clipboard, const QString &hyprctl, const QString &wtype, QObject *parent)
    : TextPaster(clipboard, parent), m_hyprctl(hyprctl.isEmpty() ? Hyprctl::executable() : hyprctl),
      m_wtype(wtype.isEmpty() ? QStandardPaths::findExecutable(QStringLiteral("wtype")) : wtype) {
    m_typingLimit.setSingleShot(true);
    m_typingLimit.setInterval(TypingLimitMs);
    connect(&m_typingLimit, &QTimer::timeout, &m_typing, &QProcess::kill);
    connect(&m_typing, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_typingLimit.stop();
        const bool typed = code == 0 && status == QProcess::NormalExit;
        finish(typed ? nullptr : QT_TR_NOOP("The text could not be typed completely."));
    });
    connect(&m_typing, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_typingLimit.stop();
        finish(QT_TR_NOOP("The text could not be typed."));
    });
}

HyprlandPaster::~HyprlandPaster() {
    m_typing.disconnect(this);
}

HyprlandPaster::Method HyprlandPaster::methodFor(const QString &text, const QByteArray &activeWindowJson) {
    const QJsonObject window = QJsonDocument::fromJson(activeWindowJson).object();
    if (window.value("address").toString().isEmpty())
        return Method::None;
    if (isTerminal(window))
        return Method::PasteInTerminal;
    return isOneShortLine(text) ? Method::Type : Method::Paste;
}

void HyprlandPaster::deliver(const QString &text) {
    if (m_hyprctl.isEmpty()) {
        deliverBy(Method::None, text);
        return;
    }
    Hyprctl::run(this, m_hyprctl, {"-j", "activewindow"}, [this, text](bool, const QByteArray &window) {
        deliverBy(methodFor(text, window), text);
    });
}

void HyprlandPaster::deliverBy(Method method, const QString &text) {
    switch (method) {
    case Method::None:
        // Nowhere to paste: leave it on the clipboard for the user.
        clipboard().setTextWithoutSaving(text);
        finish();
        return;
    case Method::Type:
        if (typingAnimated() && !m_wtype.isEmpty()) {
            type(text);
            return;
        }
        [[fallthrough]];
    case Method::Paste:
        pasteThroughClipboard(text, false);
        return;
    case Method::PasteInTerminal:
        pasteThroughClipboard(text, true);
        return;
    }
}

void HyprlandPaster::type(const QString &text) {
    // Sent over stdin: other users can read a program's arguments.
    m_typing.start(m_wtype, {"-d", QString::number(typingDelay(text.size())), "-"});
    m_typing.write(text.toUtf8());
    m_typing.closeWriteChannel();
    m_typingLimit.start();
}

void HyprlandPaster::pasteThroughClipboard(const QString &text, bool terminal) {
    clipboard().setTextWithoutSaving(text);
    QTimer::singleShot(ClipboardSettleMs, this, [this, terminal] {
        const QString script = QString::fromLatin1(PasteScript).arg(terminal ? QStringLiteral("CTRL SHIFT") : QStringLiteral("CTRL"));
        Hyprctl::run(this, m_hyprctl, {"eval", script}, [this](bool pasted, const QByteArray &) {
            finish(pasted ? nullptr : QT_TR_NOOP("The text could not be pasted. It is on your clipboard."));
        });
    });
}
