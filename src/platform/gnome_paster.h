#pragma once

#include "text_paster.h"

class GnomeShell;

// Pastes on GNOME, through Clippie's extension. Typed text goes in the way of an input
// method, so it arrives while the shortcut keys are still held. A paste through the
// clipboard needs real keys, and waits until those are up.
class GnomePaster : public TextPaster {
    Q_OBJECT

public:
    enum class Method { None, Type, Paste, PasteInTerminal };

    GnomePaster(GnomeShell &shell, ClipboardMonitor &clipboard, QObject *parent = nullptr);

    // `app` is the class of the active window. `takesText` is whether it has a text field
    // that an input method can write in.
    static Method methodFor(const QString &text, const QString &app, bool takesText);

protected:
    void deliver(const QString &text) override;

private:
    void type(const QString &text);
    void pasteThroughClipboard(const QString &text, bool terminal);

    GnomeShell &m_shell;
};
