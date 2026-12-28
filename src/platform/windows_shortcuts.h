#pragma once

#include <QPoint>
#include <QTimer>
#include <memory>

#include "shortcuts.h"

// Clippie's global shortcuts on Windows. Its own hotkeys treat AltGr as
// Ctrl+Alt, which would stop AltGr+5 from typing €, so this watches the keys
// with a hook and accepts only the left Alt. The mouse is watched only while
// the shortcut keys are held, or all the time when every drag copies.
class WindowsShortcuts : public Shortcuts {
    Q_OBJECT

public:
    explicit WindowsShortcuts(QObject *parent = nullptr);
    ~WindowsShortcuts() override;

protected:
    void applyKeys() override;
    void applyArrows() override;

private:
    class Hooks;

    void reportArrow(int key);
    void watchHold(bool chordHeld);
    void checkHold();
    void endHold();
    void pick(int index);
    void startDrag();
    void finishDrag(int distance, bool keysHeld = true);
    void finishPlainDrag(int distance, bool startedOverText);

    std::unique_ptr<Hooks> m_hooks;
    QPoint m_dragStart;
    // Runs only while exactly the shortcut keys are held.
    QTimer m_hold;
    QPoint m_holdStart;
    bool m_holdAnnounced = false;
};
