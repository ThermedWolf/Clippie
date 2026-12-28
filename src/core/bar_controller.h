#pragma once

#include <QObject>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

// What the bar shows and which copy is selected:
//   Strip   -> the thin resting bar
//   Buttons -> opened by hovering
//   Request -> another device asks to become the user's, until it is answered
//   Row     -> one row of recent copies, opened with the shortcut or a button
//   Grid    -> several rows of copies
class BarController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(Mode mode READ mode NOTIFY modeChanged)
    Q_PROPERTY(bool browsing READ browsing NOTIFY modeChanged)
    Q_PROPERTY(int selected READ selected NOTIFY selectedChanged)
    Q_PROPERTY(int columns READ columns CONSTANT)

public:
    enum Mode { Strip, Buttons, Request, Row, Grid };
    Q_ENUM(Mode)

    static constexpr int Columns = 5;

    explicit BarController(int collapseDelayMs = 250, QObject *parent = nullptr);

    Mode mode() const { return m_mode; }
    bool browsing() const { return m_mode == Row || m_mode == Grid; }
    int selected() const { return m_selected; }
    int columns() const { return Columns; }
    void setClipCount(int count);
    void setRequestWaiting(bool waiting);

    Q_INVOKABLE void setHovered(bool hovered);
    Q_INVOKABLE void toggleHistory();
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
    void chosen(int index);
    void settingsRequested();

private:
    void setMode(Mode mode);
    void select(int index);

    Mode m_mode = Strip;
    int m_selected = 0;
    int m_clipCount = 0;
    bool m_requestWaiting = false;
    QTimer m_collapse;
};
