#pragma once

#include <QObject>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

// What the bar shows and which copy is selected:
//   Strip   -> the thin resting bar
//   Buttons -> opened by hovering or with the shortcut
//   Question -> a new device, the firewall or an update needs an answer
//   Row     -> one row of recent copies, opened with the shortcut or a button
//   Grid    -> several rows of copies
//   Share   -> one copy and the friends' devices it can go to
class BarController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(Mode mode READ mode NOTIFY modeChanged)
    Q_PROPERTY(bool browsing READ browsing NOTIFY modeChanged)
    Q_PROPERTY(int selected READ selected NOTIFY selectedChanged)
    // The button the arrow keys are on, or -1 while they are not used.
    Q_PROPERTY(int activeButton READ activeButton NOTIFY activeButtonChanged)
    Q_PROPERTY(int columns READ columns CONSTANT)

public:
    enum Mode { Strip, Buttons, Question, Row, Grid, Share };
    Q_ENUM(Mode)
    // From left to right, or from top to bottom.
    enum Button { HistoryButton, PauseButton, ClearButton, SettingsButton };
    Q_ENUM(Button)

    static constexpr int Columns = 5;

    explicit BarController(int collapseDelayMs = 250, QObject *parent = nullptr);

    Mode mode() const { return m_mode; }
    bool browsing() const { return m_mode == Row || m_mode == Grid; }
    int selected() const { return m_selected; }
    int activeButton() const { return m_activeButton; }
    int columns() const { return Columns; }
    void setClipCount(int count);
    void setQuestionWaiting(bool waiting);
    // The edge the bar sits on. The arrow key that points away from it shows more, the
    // one that points to it goes back, and the other two select.
    void setSide(Qt::Edge side);
    // The arrow keys that do something on the hovered bar, each as the edge it points to.
    Qt::Edges usedArrows() const { return Qt::Edges(Qt::TopEdge | Qt::BottomEdge | Qt::LeftEdge | Qt::RightEdge) & ~Qt::Edges(m_side); }

    Q_INVOKABLE void setHovered(bool hovered);
    // Opens the buttons for the arrow keys, or closes them again.
    void toggleButtons();
    Q_INVOKABLE void toggleHistory();
    void openShare();
    Q_INVOKABLE void close();
    Q_INVOKABLE void openSettings();
    Q_INVOKABLE void moveLeft();
    Q_INVOKABLE void moveRight();
    Q_INVOKABLE void moveDown();
    Q_INVOKABLE void moveUp();
    Q_INVOKABLE void chooseSelected();
    Q_INVOKABLE void choose(int index);

signals:
    void modeChanged();
    void selectedChanged();
    void activeButtonChanged();
    void chosen(int index);
    void settingsRequested();

private:
    void move(Qt::Edge direction);
    void step(int distance);
    void showMore();
    void goBack();
    void setMode(Mode mode, int activeButton = -1);
    void select(int index);
    void activateButton(int button);

    Qt::Edge m_side = Qt::TopEdge;
    Mode m_mode = Strip;
    int m_selected = 0;
    int m_activeButton = -1;
    int m_clipCount = 0;
    bool m_questionWaiting = false;
    QTimer m_collapse;
};
