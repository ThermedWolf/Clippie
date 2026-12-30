#include "chord_tracker.h"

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

bool isPasteDigit(int key) {
    return key >= '1' && key <= '9';
}

} // namespace

void ChordTracker::setKeys(Modifiers chord, int historyKey, int barKey, const QSet<int> &taken) {
    m_chord = chord;
    m_historyKey = historyKey;
    m_barKey = barKey;
    m_taken = taken;
}

void ChordTracker::setShareKeys(Modifiers chord, const QSet<int> &taken) {
    m_shareChord = chord;
    m_takenForSharing = taken;
}

ChordTracker::Outcome ChordTracker::press(int key, Modifiers held, bool wasDown) {
    if (!held && !wasDown && (m_caughtArrows & directionOf(key))) {
        m_swallowed << key;
        return {Action::MoveInBar, true};
    }
    // Also holds back the repeats of a key that stays down after the modifiers are up.
    if (m_swallowed.contains(key))
        return {Action::None, true};
    if (m_shareChord && held == m_shareChord && isPasteDigit(key) && !m_takenForSharing.contains(key)) {
        m_swallowed << key;
        return {Action::Share, true};
    }
    if (!isChord(held) || m_taken.contains(key))
        return {};
    if (key == DragKey)
        return {Action::StartDrag, true};

    Action action = Action::None;
    if (key == m_historyKey) {
        action = Action::OpenHistory;
    } else if (key == m_barKey) {
        action = Action::OpenBar;
    } else if (isPasteDigit(key)) {
        action = Action::Paste;
    } else {
        return {};
    }
    m_swallowed << key;
    return {action, true};
}
