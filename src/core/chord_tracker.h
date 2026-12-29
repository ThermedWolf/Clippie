#pragma once

#include <QFlags>
#include <QList>
#include <QSet>
#include <Qt>

// Decides what a key press means for Clippie's shortcuts, on desktops where
// Clippie sees the keys itself. It knows nothing about any operating system.
class ChordTracker {
public:
    enum Modifier { Super = 1, Ctrl = 2, Alt = 4, Shift = 8, AltGr = 16 };
    Q_DECLARE_FLAGS(Modifiers, Modifier)

    // Keys are numbered as Windows does, with this one for the left mouse button.
    static constexpr int DragKey = 1;
    // A paste waits for the keys to be let go. When that never arrives, such as
    // after locking the screen, it must not go off much later.
    static constexpr qint64 LongestWaitMs = 10000;

    enum Arrow { LeftKey = 0x25, UpKey = 0x26, RightKey = 0x27, DownKey = 0x28 };

    enum class Action { None, OpenBar, OpenHistory, QueuePaste, StartDrag, MoveInBar };
    struct Outcome {
        Action action = Action::None;
        bool swallow = false; // The app must not see this key.
    };

    // `taken` keys belong to another program and are left alone.
    void setKeys(Modifiers chord, int historyKey, int barKey, const QSet<int> &taken);
    // These arrow keys go to the bar, repeats included. Each is named by the edge it points to.
    void setCaughtArrows(Qt::Edges arrows) { m_caughtArrows = arrows; }
    bool isChord(Modifiers held) const { return m_chord && held == m_chord; }
    bool usesDrag() const { return !m_taken.contains(DragKey); }

    // `wasDown` is whether the app already saw this key go down. It keeps such an
    // arrow key until it goes up, or the app would never hear of that.
    Outcome press(int key, Modifiers held, qint64 now, bool wasDown = false);
    // True when the app never saw the key go down.
    bool release(int key) { return m_swallowed.remove(key); }
    // Which copies to paste, counted from 0, now that only `held` is still down.
    QList<int> modifiersChanged(Modifiers held, qint64 now);

private:
    Modifiers m_chord;
    int m_historyKey = 0;
    int m_barKey = 0;
    Qt::Edges m_caughtArrows;
    QSet<int> m_taken;
    QSet<int> m_swallowed;
    QList<int> m_waiting;
    qint64 m_waitingSince = 0;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(ChordTracker::Modifiers)
