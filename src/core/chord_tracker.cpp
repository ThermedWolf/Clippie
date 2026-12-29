#include "chord_tracker.h"

#include <utility>

namespace {

Qt::Edges directionOf(int key) {
    switch (key) {
    case ChordTracker::LeftKey:
        return Qt::LeftEdge;
    case ChordTracker::UpKey:
        return Qt::TopEdge;
    case ChordTracker::RightKey:
        return Qt::RightEdge;
    case ChordTracker::DownKey:
        return Qt::BottomEdge;
    default:
        return {};
    }
}

} // namespace

void ChordTracker::setKeys(Modifiers chord, int historyKey, int barKey, const QSet<int> &taken) {
    m_chord = chord;
    m_historyKey = historyKey;
    m_barKey = barKey;
    m_taken = taken;
    m_waiting.clear();
}

ChordTracker::Outcome ChordTracker::press(int key, Modifiers held, qint64 now, bool wasDown) {
    if (!held && !wasDown && (m_caughtArrows & directionOf(key))) {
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
    } else if (key == m_barKey) {
        action = Action::OpenBar;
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
