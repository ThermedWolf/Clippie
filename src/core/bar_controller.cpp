#include "bar_controller.h"

#include <algorithm>
#include <utility>

namespace {

Qt::Edge oppositeOf(Qt::Edge side) {
    switch (side) {
    case Qt::BottomEdge:
        return Qt::TopEdge;
    case Qt::LeftEdge:
        return Qt::RightEdge;
    case Qt::RightEdge:
        return Qt::LeftEdge;
    case Qt::TopEdge:
        break;
    }
    return Qt::BottomEdge;
}

} // namespace

BarController::BarController(int collapseDelayMs, QObject *parent) : QObject(parent) {
    // The pointer may slip off the edge for a moment without the bar closing.
    m_collapse.setSingleShot(true);
    m_collapse.setInterval(collapseDelayMs);
    connect(&m_collapse, &QTimer::timeout, this, [this] {
        if (m_mode == Buttons)
            close();
    });
}

void BarController::setClipCount(int count) {
    m_clipCount = count;
    select(m_selected);
}

void BarController::setQuestionWaiting(bool waiting) {
    m_questionWaiting = waiting;
    if (waiting && !browsing() && m_mode != Share)
        setMode(Question);
    else if (!waiting && m_mode == Question)
        setMode(Strip);
}

void BarController::setSide(Qt::Edge side) {
    if (m_side == side)
        return;
    close(); // What is open belongs to the old place, and so do its arrow keys.
    m_side = side;
}

void BarController::setHovered(bool hovered) {
    if (!hovered) {
        m_collapse.start();
        return;
    }
    m_collapse.stop();
    if (m_mode == Strip)
        setMode(Buttons);
}

// No pointer has to be there, so the bar needs the keyboard at once: the arrow keys,
// Enter and Esc are the way on and the way out.
void BarController::toggleButtons() {
    m_collapse.stop();
    if (m_mode == Buttons && m_activeButton >= 0)
        close();
    else if (m_mode == Buttons)
        activateButton(HistoryButton);
    else
        setMode(Buttons, HistoryButton);
}

void BarController::toggleHistory() {
    if (browsing()) {
        close();
        return;
    }
    select(0);
    setMode(Row);
}

void BarController::openShare() {
    m_collapse.stop();
    setMode(Share);
}

void BarController::close() {
    setMode(m_questionWaiting ? Question : Strip);
}

void BarController::openSettings() {
    close();
    emit settingsRequested();
}

void BarController::moveLeft() {
    move(Qt::LeftEdge);
}

void BarController::moveRight() {
    move(Qt::RightEdge);
}

void BarController::moveUp() {
    move(Qt::TopEdge);
}

void BarController::moveDown() {
    move(Qt::BottomEdge);
}

void BarController::move(Qt::Edge direction) {
    if (direction == m_side)
        goBack();
    else if (direction == oppositeOf(m_side))
        showMore();
    else
        step(direction == Qt::LeftEdge || direction == Qt::TopEdge ? -1 : 1);
}

void BarController::step(int distance) {
    if (m_mode != Buttons)
        select(m_selected + distance);
    else if (distance < 0)
        activateButton(m_activeButton - 1);
    else // The history button is the colored one, so the first press moves on from there.
        activateButton(std::max(m_activeButton, int(HistoryButton)) + 1);
}

// Opens what the active button opens. Pausing and clearing take Enter.
void BarController::showMore() {
    if (m_mode == Buttons && m_activeButton <= HistoryButton)
        toggleHistory();
    else if (m_mode == Buttons && m_activeButton == SettingsButton)
        openSettings();
    else if (m_mode == Row)
        setMode(Grid);
    else if (m_mode == Grid)
        select(m_selected + Columns);
}

// Walks back through the rows, then to the single row, then closes the bar.
void BarController::goBack() {
    if (m_mode == Row)
        close();
    else if (m_mode == Grid && m_selected < Columns)
        setMode(Row);
    else if (m_mode == Grid)
        select(m_selected - Columns);
}

void BarController::chooseSelected() {
    choose(m_selected);
}

void BarController::choose(int index) {
    if (!browsing() || index < 0 || index >= m_clipCount)
        return;
    emit chosen(index);
    close();
}

void BarController::setMode(Mode mode, int activeButton) {
    if (m_mode == mode)
        return;
    m_mode = mode;
    if (std::exchange(m_activeButton, activeButton) != activeButton)
        emit activeButtonChanged();
    emit modeChanged();
}

void BarController::select(int index) {
    const int bounded = std::clamp(index, 0, std::max(0, m_clipCount - 1));
    if (m_selected == bounded)
        return;
    m_selected = bounded;
    emit selectedChanged();
}

void BarController::activateButton(int button) {
    const int bounded = std::clamp(button, int(HistoryButton), int(SettingsButton));
    if (m_activeButton == bounded)
        return;
    m_activeButton = bounded;
    emit activeButtonChanged();
}
