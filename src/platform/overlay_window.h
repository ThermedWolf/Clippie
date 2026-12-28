#pragma once

#include <QQuickWindow>
#include <QRect>
#include <QtQmlIntegration/qqmlintegration.h>

// A frameless window that floats above other apps without taking focus. On
// Wayland it is a layer-shell surface, elsewhere an always-on-top tool window.
class OverlayWindow : public QQuickWindow {
    Q_OBJECT
    QML_ELEMENT
    // Only this part receives the pointer; clicks elsewhere reach the app below.
    // An empty area means the whole window.
    Q_PROPERTY(QRect inputArea READ inputArea WRITE setInputArea NOTIFY inputAreaChanged)
    // Takes the keyboard and rises above fullscreen apps.
    Q_PROPERTY(bool grabsKeyboard READ grabsKeyboard WRITE setGrabsKeyboard NOTIFY grabsKeyboardChanged)
    // Covers the whole screen instead of docking to its top edge.
    Q_PROPERTY(bool coversScreen READ coversScreen WRITE setCoversScreen NOTIFY coversScreenChanged)
    // Shows something without ever receiving the pointer.
    Q_PROPERTY(bool ignoresPointer READ ignoresPointer WRITE setIgnoresPointer NOTIFY ignoresPointerChanged)

public:
    explicit OverlayWindow(QWindow *parent = nullptr);

    QRect inputArea() const { return m_inputArea; }
    void setInputArea(const QRect &area);
    bool grabsKeyboard() const { return m_grabsKeyboard; }
    void setGrabsKeyboard(bool grabs);
    bool coversScreen() const { return m_coversScreen; }
    void setCoversScreen(bool covers);
    bool ignoresPointer() const { return flags().testFlag(Qt::WindowTransparentForInput); }
    void setIgnoresPointer(bool ignores);

signals:
    void inputAreaChanged();
    void grabsKeyboardChanged();
    void coversScreenChanged();
    void ignoresPointerChanged();

private:
    QRect m_inputArea;
    bool m_grabsKeyboard = false;
    bool m_coversScreen = false;
};
