#pragma once

#include <QPoint>
#include <QTimer>
#include <memory>

#include "shortcuts.h"
#include "windows_field.h"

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
    void lookForField();
    void pick(int index);
    void announcePicks();
    void startDrag();
    void finishDrag(int distance, bool keysHeld = true);
    static bool plainDragCopies(bool startedOverText);
    void finishPlainDrag(int distance, bool startedOverText);

    std::unique_ptr<Hooks> m_hooks;
    QPoint m_dragStart;
    // Runs only while exactly the shortcut keys are held.
    QTimer m_hold;
    QPoint m_holdStart;
    bool m_holdAnnounced = false;
    // Where the user types, looked up as soon as the keys are held. Picks wait a
    // moment for the answer.
    WindowsField::Finder m_finder;
    int m_search = 0;
    bool m_searching = false;
    HWND m_searchedWindow = nullptr;
    QRect m_field;
    QList<int> m_waitingPicks;
    QTimer m_fieldLimit;
};
