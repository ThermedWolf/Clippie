#include "gnome_paster.h"

#include <QDBusPendingReply>
#include <QTimer>

#include "gnome_shell.h"
#include "terminal_names.h"

namespace {
// Lets GNOME see the new clipboard before the app is told to paste it.
constexpr int ClipboardSettleMs = 60;
} // namespace

GnomePaster::GnomePaster(GnomeShell &shell, ClipboardMonitor &clipboard, QObject *parent)
    : TextPaster(clipboard, parent), m_shell(shell) {}

GnomePaster::Method GnomePaster::methodFor(const QString &text, const QString &app, bool takesText) {
    if (app.isEmpty())
        return Method::None;
    if (TerminalNames::isTerminal(app))
        return Method::PasteInTerminal;
    return takesText && isOneShortLine(text) ? Method::Type : Method::Paste;
}

void GnomePaster::deliver(const QString &text) {
    m_shell.call(this, QStringLiteral("ActiveWindow"), {}, [this, text](const QDBusPendingCall &answer) {
        const QDBusPendingReply<QString, bool> reply = answer;
        const Method method = reply.isError() ? Method::None : methodFor(text, reply.argumentAt<0>(), reply.argumentAt<1>());
        if (method == Method::None) {
            // Nowhere to paste: leave it on the clipboard for the user.
            placeOnClipboard(text);
            finish();
        } else if (method == Method::Type && typingAnimated()) {
            type(text);
        } else {
            pasteThroughClipboard(text, method == Method::PasteInTerminal);
        }
    });
}

void GnomePaster::type(const QString &text) {
    m_shell.call(this, QStringLiteral("Type"), {text, uint(typingDelay(text.size()))}, [this](const QDBusPendingCall &answer) {
        finish(answer.isError() ? QT_TR_NOOP("The text could not be typed completely.") : nullptr);
    });
}

void GnomePaster::pasteThroughClipboard(const QString &text, bool terminal) {
    if (!placeOnClipboard(text, terminal ? Target::Terminal : Target::App))
        return;
    QTimer::singleShot(ClipboardSettleMs, this, [this, terminal] {
        m_shell.call(this, QStringLiteral("Paste"), {terminal}, [this](const QDBusPendingCall &answer) {
            finish(answer.isError() ? QT_TR_NOOP("The copy could not be pasted. It is on your clipboard.") : nullptr);
        });
    });
}
