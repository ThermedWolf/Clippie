#pragma once

#include <QProcess>
#include <QTimer>

#include "text_paster.h"

// Pastes on Hyprland: types through wtype, and has the compositor press Ctrl+V.
class HyprlandPaster : public TextPaster {
    Q_OBJECT

public:
    enum class Method { None, Type, Paste, PasteInTerminal };

    // Tests pass fake executables; empty means the running session's.
    explicit HyprlandPaster(ClipboardMonitor &clipboard, const QString &hyprctl = {}, const QString &wtype = {},
                            QObject *parent = nullptr);
    ~HyprlandPaster() override;

    static Method methodFor(const QString &text, const QByteArray &activeWindowJson);

protected:
    void deliver(const QString &text) override;

private:
    void deliverBy(Method method, const QString &text);
    void type(const QString &text);
    void pasteThroughClipboard(const QString &text, bool terminal);

    QString m_hyprctl;
    QString m_wtype;
    QProcess m_typing;
    QTimer m_typingLimit;
};
