#include "bar_controller.h"

#include <algorithm>
#include <utility>

BarController::BarController(int collapseDelayMs, QObject *parent) : QObject(parent) {
    // The pointer may slip off the edge for a moment without the bar closing.
    m_collapse.setSingleShot(true);
    m_collapse.setInterval(collapseDelayMs);
    connect(&m_collapse, &QTimer::timeout, this, [this] {
        if (m_mode == Buttons)
            setMode(Strip);
    });
}

void BarController::setClipCount(int count) {
    m_clipCount = count;
    select(m_selected);
}

void BarController::setQuestionWaiting(bool waiting) {
    m_questionWaiting = waiting;
    if (waiting && !browsing())
        setMode(Question);
    else if (!waiting && m_mode == Question)
        setMode(Strip);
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

void BarController::toggleHistory() {
    if (browsing()) {
        close();
        return;
    }
    select(0);
    setMode(Row);
}

void BarController::close() {
    setMode(m_questionWaiting ? Question : Strip);
}

void BarController::openSettings() {
    close();
    emit settingsRequested();
}

void BarController::moveLeft() {
    if (m_mode == Buttons)
        activateButton(m_activeButton - 1);
    else
        select(m_selected - 1);
}

void BarController::moveRight() {
    // The history button is the colored one, so the first press moves on from there.
    if (m_mode == Buttons)
        activateButton(std::max(m_activeButton, int(HistoryButton)) + 1);
    else
        select(m_selected + 1);
}

// Down opens what the active button opens. Pausing and clearing take Enter.
void BarController::moveDown() {
    if (m_mode == Buttons && m_activeButton <= HistoryButton)
        toggleHistory();
    else if (m_mode == Buttons && m_activeButton == SettingsButton)
        openSettings();
    else if (m_mode == Row)
        setMode(Grid);
    else if (m_mode == Grid)
        select(m_selected + Columns);
}

// Up walks back through the rows, then to the single row, then closes the bar.
void BarController::moveUp() {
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

void BarController::setMode(Mode mode) {
    if (m_mode == mode)
        return;
    m_mode = mode;
    if (std::exchange(m_activeButton, -1) != -1)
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
