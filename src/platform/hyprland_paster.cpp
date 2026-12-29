#include "hyprland_paster.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

#include "hyprctl.h"

namespace {

constexpr int ReplyLimitMs = 1000;
// Lets the compositor see the new clipboard before the app is told to paste it.
constexpr int ClipboardSettleMs = 40;

// Not when the user has gone to another window meanwhile: a password must not end up there.
// Releasing the key a moment later avoids Hyprland leaving it stuck down.
constexpr auto PasteScript = R"(local window = hl.get_active_window()
if not window or window.address ~= "%1" then error("another window") end
local key = { mods = "%2", key = "V", state = "down" }
hl.dispatch(hl.dsp.send_key_state(key))
hl.timer(function()
  key.state = "up"
  hl.dispatch(hl.dsp.send_key_state(key))
end, { timeout = 50, type = "oneshot" }))";

// Presses one key, unless the user has gone to another window meanwhile.
constexpr auto TypeScript = R"(/eval local window = hl.get_active_window()
if not window or window.address ~= "%1" then error("another window") end
for _, state in ipairs({ "down", "up" }) do
  hl.dispatch(hl.dsp.send_key_state({ mods = "%2", key = "code:%3", state = state }))
end)";

bool isTerminal(const QJsonObject &window) {
    // Omarchy tags every terminal; tags added by a rule end in "*".
    const QJsonArray tags = window.value("tags").toArray();
    if (tags.contains(QStringLiteral("terminal")) || tags.contains(QStringLiteral("terminal*")))
        return true;
    const QStringList &names = Hyprctl::terminalNames();
    const QString windowClass = window.value("class").toString();
    return std::any_of(names.begin(), names.end(), [&](const QString &name) {
        return windowClass.contains(name, Qt::CaseInsensitive);
    });
}

} // namespace

HyprlandPaster::Session HyprlandPaster::runningSession() {
    return {Hyprctl::executable(), Hyprctl::socket(QStringLiteral(".socket.sock")), &HyprlandKeys::currentKeymap};
}

HyprlandPaster::HyprlandPaster(ClipboardMonitor &clipboard, const Session &session, QObject *parent)
    : TextPaster(clipboard, parent), m_session(session) {
    m_nextStroke.setSingleShot(true);
    m_nextStroke.setTimerType(Qt::PreciseTimer);
    connect(&m_nextStroke, &QTimer::timeout, this, &HyprlandPaster::typeNext);
    m_replyLimit.setSingleShot(true);
    m_replyLimit.setInterval(ReplyLimitMs);
    connect(&m_replyLimit, &QTimer::timeout, this, [this] { finishTyping(false); });
    // Hyprland answers each command and then hangs up.
    connect(&m_commands, &QLocalSocket::disconnected, this, &HyprlandPaster::readReply);
    connect(&m_commands, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError error) {
        if (error != QLocalSocket::PeerClosedError)
            finishTyping(false);
    });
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
    if (m_session.hyprctl.isEmpty()) {
        deliverBy(Method::None, text);
        return;
    }
    Hyprctl::run(this, m_session.hyprctl, {"-j", "activewindow"}, [this, text](bool, const QByteArray &window) {
        m_window = QJsonDocument::fromJson(window).object().value("address").toString().toLatin1();
        deliverBy(methodFor(text, window), text);
    });
}

void HyprlandPaster::deliverBy(Method method, const QString &text) {
    switch (method) {
    case Method::None:
        // Nowhere to paste: leave it on the clipboard for the user.
        placeOnClipboard(text);
        finish();
        return;
    case Method::Type:
        if (typingAnimated() && type(text))
            return;
        [[fallthrough]];
    case Method::Paste:
        pasteThroughClipboard(text, false);
        return;
    case Method::PasteInTerminal:
        pasteThroughClipboard(text, true);
        return;
    }
}

bool HyprlandPaster::type(const QString &text) {
    const auto strokes = HyprlandKeys::strokesFor(text, m_session.keymap());
    if (!strokes)
        return false;
    m_strokes = *strokes;
    m_typed = 0;
    typeNext();
    return true;
}

// Over the socket and not through hyprctl: other users can read a program's arguments.
void HyprlandPaster::typeNext() {
    const HyprlandKeys::Stroke &stroke = m_strokes.at(m_typed);
    m_replyLimit.start();
    m_commands.connectToServer(m_session.commandSocket);
    if (!m_commands.isOpen()) // It failed right away.
        return;
    m_commands.write(QByteArray(TypeScript)
                         .replace("%1", m_window)
                         .replace("%2", stroke.modifiers)
                         .replace("%3", QByteArray::number(stroke.keycode)));
}

void HyprlandPaster::readReply() {
    if (m_strokes.isEmpty()) // Given up already.
        return;
    m_replyLimit.stop();
    if (m_commands.readAll().trimmed() != "ok")
        finishTyping(false);
    else if (++m_typed == m_strokes.size())
        finishTyping(true);
    else
        m_nextStroke.start(typingDelay(m_strokes.size()));
}

void HyprlandPaster::finishTyping(bool complete) {
    if (m_strokes.isEmpty())
        return;
    m_strokes.clear();
    m_replyLimit.stop();
    m_commands.abort();
    finish(complete ? nullptr : QT_TR_NOOP("The text could not be typed completely."));
}

void HyprlandPaster::pasteThroughClipboard(const QString &text, bool terminal) {
    placeOnClipboard(text);
    QTimer::singleShot(ClipboardSettleMs, this, [this, terminal] {
        const QString keys = terminal ? QStringLiteral("CTRL SHIFT") : QStringLiteral("CTRL");
        const QString script = QString::fromLatin1(PasteScript).arg(QString::fromLatin1(m_window), keys);
        Hyprctl::run(this, m_session.hyprctl, {"eval", script}, [this](bool pasted, const QByteArray &) {
            finish(pasted ? nullptr : QT_TR_NOOP("The text could not be pasted. It is on your clipboard."));
        });
    });
}
