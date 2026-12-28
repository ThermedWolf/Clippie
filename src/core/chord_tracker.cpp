#include "chord_tracker.h"

#include <utility>

void ChordTracker::setKeys(Modifiers chord, int historyKey, const QSet<int> &taken) {
    m_chord = chord;
    m_historyKey = historyKey;
    m_taken = taken;
    m_waiting.clear();
}

ChordTracker::Outcome ChordTracker::press(int key, Modifiers held, qint64 now, bool wasDown) {
    if (m_catchesArrows && !held && !wasDown && (key == LeftKey || key == RightKey || key == DownKey)) {
        m_swallowed << key;
        return {Action::MoveInBar, true};
    }
    // Also holds back the repeats of a key that stays down after the modifiers are up.
    if (m_swallowed.contains(key))
        return {Action::None, true};
    if (!isChord(held) || m_taken.contains(key))
        return {};
    if (key == DragKey)
        return {Action::StartDrag, true};

    Action action = Action::None;
    if (key == m_historyKey) {
        action = Action::OpenHistory;
    } else if (key >= '1' && key <= '9') {
        action = Action::QueuePaste;
        m_waiting << key - '1';
        m_waitingSince = now;
    } else {
        return {};
    }
    m_swallowed << key;
    return {action, true};
}

QList<int> ChordTracker::modifiersChanged(Modifiers held, qint64 now) {
    if (held & m_chord)
        return {};
    const QList<int> pastes = std::exchange(m_waiting, {});
    return now - m_waitingSince <= LongestWaitMs ? pastes : QList<int>();
}
