#pragma once

#include <QTimer>

#include "text_paster.h"
#include "windows_input.h"

// Pastes on Windows: types letters as Unicode input, or presses Ctrl+V.
class WindowsPaster : public TextPaster {
    Q_OBJECT

public:
    explicit WindowsPaster(ClipboardMonitor &clipboard, QObject *parent = nullptr);

protected:
    void deliver(const QString &text) override;

private:
    void deliverTo(const WindowsInput::ActiveApp &app, const QString &text);
    void typeNext();
    void pasteThroughClipboard(const WindowsInput::ActiveApp &app, const QString &text);

    QTimer m_typing;
    QString m_untyped;
    HWND m_target = nullptr;
};
