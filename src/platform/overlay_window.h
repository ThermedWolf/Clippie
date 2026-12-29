#pragma once

#include <QQuickWindow>
#include <QRect>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

// A frameless window that floats above other apps without taking focus. On
// Wayland it is a layer-shell surface, elsewhere an always-on-top tool window
// that places itself. On GNOME, which has no layers, it is one on XWayland that the
// desktop leaves alone, and Clippie's extension passes it the keys.
class OverlayWindow : public QQuickWindow {
    Q_OBJECT
    QML_ELEMENT
    // Only this part receives the pointer; clicks elsewhere reach the app below.
    // An empty area means the whole window.
    Q_PROPERTY(QRect inputArea READ inputArea WRITE setInputArea NOTIFY inputAreaChanged)
    // Takes the keyboard and rises above fullscreen apps.
    Q_PROPERTY(bool grabsKeyboard READ grabsKeyboard WRITE setGrabsKeyboard NOTIFY grabsKeyboardChanged)
    // The edge of the screen it docks to, in the middle of that edge.
    Q_PROPERTY(Qt::Edge edge READ edge WRITE setEdge NOTIFY edgeChanged)
    // Covers the whole screen instead of docking to an edge.
    Q_PROPERTY(bool coversScreen READ coversScreen WRITE setCoversScreen NOTIFY coversScreenChanged)
    // Stays visible over an app that fills the screen, without taking the keyboard.
    Q_PROPERTY(bool aboveFullscreen READ aboveFullscreen WRITE setAboveFullscreen NOTIFY aboveFullscreenChanged)
    // Shows something without ever receiving the pointer.
    Q_PROPERTY(bool ignoresPointer READ ignoresPointer WRITE setIgnoresPointer NOTIFY ignoresPointerChanged)

public:
    explicit OverlayWindow(QWindow *parent = nullptr);
    ~OverlayWindow() override;

    QRect inputArea() const { return m_inputArea; }
    void setInputArea(const QRect &area);
    bool grabsKeyboard() const { return m_grabsKeyboard; }
    void setGrabsKeyboard(bool grabs);
    Qt::Edge edge() const { return m_edge; }
    void setEdge(Qt::Edge edge);
    bool coversScreen() const { return m_coversScreen; }
    void setCoversScreen(bool covers);
    bool aboveFullscreen() const { return m_aboveFullscreen; }
    void setAboveFullscreen(bool above);
    bool ignoresPointer() const { return flags().testFlag(Qt::WindowTransparentForInput); }
    void setIgnoresPointer(bool ignores);

    // Gives `window` the keyboard, also when this one has just handed it back.
    Q_INVOKABLE void bringForward(QWindow *window);
    // Goes to the screen where the middle of `area` is, if there is one. False when that
    // is another screen while this window is visible, since it cannot move then.
    Q_INVOKABLE bool moveToScreenOf(const QRect &area);

signals:
    // The user moved on to another window while this one had the keyboard.
    void keyboardLost();
    void inputAreaChanged();
    void grabsKeyboardChanged();
    void edgeChanged();
    void coversScreenChanged();
    void aboveFullscreenChanged();
    void ignoresPointerChanged();

protected:
    bool event(QEvent *event) override;
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;

private:
    void placeOnScreen();
    void applyAnchors();
    void applyMask();
    void updateMask();
    // On GNOME: whether an app fills this screen and the window has to make way.
    bool isBehindFullscreen() const;
    void takeKeyboard();
    void returnKeyboard();
    // Windows only: goes behind an app that fills the screen, such as a video.
    void watchFullscreenApps();
    void updateStacking();

    QRect m_inputArea;
    Qt::Edge m_edge = Qt::TopEdge;
    QTimer m_maskShrink;
    QTimer m_checkStacking;
    quintptr m_previousWindow = 0;
    bool m_watchesFullscreen = false;
    bool m_grabsKeyboard = false;
    bool m_coversScreen = false;
    bool m_aboveFullscreen = false;
};
