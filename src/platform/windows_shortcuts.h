#pragma once

#include <QPoint>
#include <memory>

#include "shortcuts.h"

// Clippie's global shortcuts on Windows. Its own hotkeys treat AltGr as
// Ctrl+Alt, which would stop AltGr+5 from typing €, so this watches the keys
// with a hook and accepts only the left Alt. The mouse is watched only while
// the shortcut keys are held.
class WindowsShortcuts : public Shortcuts {
    Q_OBJECT

public:
    explicit WindowsShortcuts(QObject *parent = nullptr);
    ~WindowsShortcuts() override;

protected:
    void applyKeys() override;

private:
    class Hooks;

    void startDrag();
    void finishDrag(int distance);

    std::unique_ptr<Hooks> m_hooks;
    QPoint m_dragStart;
};
