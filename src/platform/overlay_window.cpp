#include "overlay_window.h"

#include <QGuiApplication>
#include <QScreen>
#include <utility>

#ifdef CLIPPIE_LINUX_DESKTOP
#include <LayerShellQt/window.h>

#include "gnome_shell.h"
#endif
#ifdef Q_OS_WIN
#include "windows_input.h"
#include <shellapi.h>
#endif

namespace {

#ifdef CLIPPIE_LINUX_DESKTOP
using LayerWindow = LayerShellQt::Window;

// Null on X11 and in the offscreen tests, which have no layer shell.
LayerWindow *layerWindow(QWindow *window) {
    return QGuiApplication::platformName().startsWith(QLatin1String("wayland")) ? LayerWindow::get(window) : nullptr;
}

// Null on other desktops.
GnomeShell *gnomeShell() {
    return QGuiApplication::platformName() == QLatin1String("xcb") ? GnomeShell::instance() : nullptr;
}

LayerWindow::Anchor anchorOf(Qt::Edge edge) {
    switch (edge) {
    case Qt::LeftEdge:
        return LayerWindow::AnchorLeft;
    case Qt::RightEdge:
        return LayerWindow::AnchorRight;
    case Qt::BottomEdge:
        return LayerWindow::AnchorBottom;
    case Qt::TopEdge:
        break;
    }
    return LayerWindow::AnchorTop;
}
#endif

// A little longer than the panel takes to close.
constexpr int MaskShrinkMs = 260;

// On Windows and X11 the mask also cuts off what is drawn.
bool maskCutsDrawing() {
    const QString platform = QGuiApplication::platformName();
    return platform == QLatin1String("windows") || platform == QLatin1String("xcb");
}

#ifdef Q_OS_WIN
// Long enough for a closing fullscreen app to really be gone.
constexpr int CheckStackingMs = 500;
constexpr UINT FullscreenMessage = WM_APP + 1;

// The offscreen tests have no real windows.
bool hasNativeWindows() {
    return QGuiApplication::platformName() == QLatin1String("windows");
}

HWND handleOf(const QWindow *window) {
    return reinterpret_cast<HWND>(window->winId());
}

bool isFullscreenAppActive() {
    const auto app = WindowsInput::activeApp();
    DWORD processId = 0;
    GetWindowThreadProcessId(app.window, &processId);
    if (app.kind == WindowsInput::ActiveApp::Kind::None || processId == GetCurrentProcessId())
        return false;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof monitor;
    RECT window{};
    return GetMonitorInfoW(MonitorFromWindow(app.window, MONITOR_DEFAULTTONEAREST), &monitor)
        && GetWindowRect(app.window, &window) && EqualRect(&window, &monitor.rcMonitor);
}
#endif

// What panels leave free.
QRect availableArea(const QScreen &screen) {
#ifdef CLIPPIE_LINUX_DESKTOP
    if (const GnomeShell *shell = gnomeShell()) {
        const QRect area = shell->workArea(screen);
        if (area.isValid())
            return area;
    }
#endif
    return screen.availableGeometry();
}

} // namespace

OverlayWindow::OverlayWindow(QWindow *parent) : QQuickWindow(parent) {
    setColor(Qt::transparent);
    setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
#ifdef CLIPPIE_LINUX_DESKTOP
    if (auto *layer = layerWindow(this)) {
        layer->setScope(QStringLiteral("clippie"));
        layer->setLayer(LayerWindow::LayerTop);
        applyAnchors();
        layer->setKeyboardInteractivity(LayerWindow::KeyboardInteractivityNone);
        return;
    }
#endif
    // Only Wayland places the window for us.
    connect(this, &QWindow::widthChanged, this, &OverlayWindow::placeOnScreen);
    connect(this, &QWindow::heightChanged, this, &OverlayWindow::placeOnScreen);
    connect(this, &QWindow::screenChanged, this, &OverlayWindow::placeOnScreen);
    connect(this, &OverlayWindow::edgeChanged, this, &OverlayWindow::placeOnScreen);
    connect(this, &OverlayWindow::coversScreenChanged, this, &OverlayWindow::placeOnScreen);
    if (screen()) {
        connect(screen(), &QScreen::availableGeometryChanged, this, &OverlayWindow::placeOnScreen);
        // Queued, because the window itself still has the old scale at that moment.
        connect(screen(), &QScreen::logicalDotsPerInchChanged, this, &OverlayWindow::placeOnScreen, Qt::QueuedConnection);
    }
    m_maskShrink.setSingleShot(true);
    m_maskShrink.setInterval(MaskShrinkMs);
    connect(&m_maskShrink, &QTimer::timeout, this, &OverlayWindow::applyMask);
#ifdef CLIPPIE_LINUX_DESKTOP
    if (GnomeShell *shell = gnomeShell()) {
        // GNOME would show it in the overview, animate it and keep it on one workspace.
        setFlag(Qt::BypassWindowManagerHint);
        connect(shell, &GnomeShell::workAreasChanged, this, &OverlayWindow::placeOnScreen);
        connect(shell, &GnomeShell::fullscreenChanged, this, &OverlayWindow::applyMask);
        connect(this, &QWindow::screenChanged, this, &OverlayWindow::applyMask);
        connect(shell, &GnomeShell::focusChanged, this, [this] {
            if (m_grabsKeyboard)
                emit keyboardLost();
        });
    }
#endif
#ifdef Q_OS_WIN
    m_checkStacking.setSingleShot(true);
    m_checkStacking.setInterval(CheckStackingMs);
    connect(&m_checkStacking, &QTimer::timeout, this, &OverlayWindow::updateStacking);
    connect(this, &QWindow::visibleChanged, this, &OverlayWindow::watchFullscreenApps);
    connect(this, &QWindow::activeChanged, this, [this] {
        if (hasNativeWindows() && m_grabsKeyboard && !isActive())
            emit keyboardLost();
    });
#endif
}

OverlayWindow::~OverlayWindow() {
#ifdef Q_OS_WIN
    if (m_watchesFullscreen) {
        APPBARDATA bar{};
        bar.cbSize = sizeof bar;
        bar.hWnd = handleOf(this);
        SHAppBarMessage(ABM_REMOVE, &bar);
    }
#endif
}

void OverlayWindow::placeOnScreen() {
    if (!screen())
        return;
    const QRect area = m_coversScreen ? screen()->geometry() : availableArea(*screen());
#ifdef CLIPPIE_LINUX_DESKTOP
    // GNOME takes a window as large as the screen for a fullscreen app, and hides its panel.
    if (m_coversScreen && gnomeShell())
        resize(area.width(), area.height() - 1);
#endif
    QPoint place = area.topLeft() + QPoint(area.width() - width(), area.height() - height()) / 2;
    if (m_edge == Qt::LeftEdge)
        place.setX(area.x());
    else if (m_edge == Qt::RightEdge)
        place.setX(area.x() + area.width() - width());
    else if (m_edge == Qt::BottomEdge)
        place.setY(area.y() + area.height() - height());
    else
        place.setY(area.y());
    setPosition(place);
}

void OverlayWindow::applyAnchors() {
#ifdef CLIPPIE_LINUX_DESKTOP
    if (auto *layer = layerWindow(this)) {
        const LayerWindow::Anchors all{LayerWindow::AnchorTop, LayerWindow::AnchorBottom, LayerWindow::AnchorLeft, LayerWindow::AnchorRight};
        layer->setAnchors(m_coversScreen ? all : LayerWindow::Anchors(anchorOf(m_edge)));
        // Zero keeps clear of panels without reserving space for the bar itself.
        layer->setExclusiveZone(m_coversScreen ? -1 : 0);
    }
#endif
    update(); // As in setGrabsKeyboard.
}

void OverlayWindow::setEdge(Qt::Edge edge) {
    if (m_edge == edge)
        return;
    m_edge = edge;
    applyAnchors();
    emit edgeChanged();
}

void OverlayWindow::setInputArea(const QRect &area) {
    if (m_inputArea == area)
        return;
    const bool shrinksLater = maskCutsDrawing() && !area.isEmpty() && !m_inputArea.isEmpty() && !isBehindFullscreen();
    m_inputArea = area;
    if (shrinksLater) {
        // Only once the panel has finished closing.
        setMask(mask().boundingRect().united(area));
        m_maskShrink.start();
    } else {
        applyMask();
    }
    emit inputAreaChanged();
}

bool OverlayWindow::event(QEvent *event) {
    // Qt turns the mask into real pixels only once, so at another scale it is beside the panel.
    if (event->type() == QEvent::DevicePixelRatioChange)
        setMask(mask());
    return QQuickWindow::event(event);
}

void OverlayWindow::applyMask() {
    if (isBehindFullscreen())
        setMask(QRect(-1, -1, 1, 1)); // Nothing of the window is left to see or to click.
    else
        setMask(m_inputArea.isEmpty() ? QRegion() : QRegion(m_inputArea));
    // Qt sends X the mask only with the next event or frame. After closing there is none, and the
    // empty area would keep taking clicks.
    update();
}

// A panel that is still closing keeps its mask until m_maskShrink ends.
void OverlayWindow::updateMask() {
    if (!m_maskShrink.isActive() || isBehindFullscreen())
        applyMask();
}

bool OverlayWindow::isBehindFullscreen() const {
#ifdef CLIPPIE_LINUX_DESKTOP
    const GnomeShell *shell = gnomeShell();
    // One that covers the screen for its clicks closes the bar, which is above the app then.
    const bool catchesClicks = m_coversScreen && !ignoresPointer();
    return shell && !m_grabsKeyboard && !m_aboveFullscreen && !catchesClicks && screen() && shell->isFullscreen(screen()->name());
#else
    return false;
#endif
}

void OverlayWindow::setGrabsKeyboard(bool grabs) {
    if (m_grabsKeyboard == grabs)
        return;
    if (!grabs)
        returnKeyboard(); // While still active: Windows lets only the active app pass it on.
    m_grabsKeyboard = grabs;
    setFlag(Qt::WindowDoesNotAcceptFocus, !grabs);
    if (grabs)
        takeKeyboard();
#ifdef CLIPPIE_LINUX_DESKTOP
    if (auto *layer = layerWindow(this)) {
        layer->setLayer(grabs || m_aboveFullscreen ? LayerWindow::LayerOverlay : LayerWindow::LayerTop);
        layer->setKeyboardInteractivity(grabs ? LayerWindow::KeyboardInteractivityExclusive
                                              : LayerWindow::KeyboardInteractivityNone);
    }
#endif
    updateMask();
    // Layer changes are only applied with the next frame, which an idle window never draws.
    update();
    emit grabsKeyboardChanged();
}

void OverlayWindow::setCoversScreen(bool covers) {
    if (m_coversScreen == covers)
        return;
    m_coversScreen = covers;
    applyAnchors();
    emit coversScreenChanged();
}

// On Windows a window that covers the screen already stays on top.
void OverlayWindow::setAboveFullscreen(bool above) {
    if (m_aboveFullscreen == above)
        return;
    m_aboveFullscreen = above;
#ifdef CLIPPIE_LINUX_DESKTOP
    if (auto *layer = layerWindow(this))
        layer->setLayer(above || m_grabsKeyboard ? LayerWindow::LayerOverlay : LayerWindow::LayerTop);
#endif
    updateMask();
    emit aboveFullscreenChanged();
}

void OverlayWindow::setIgnoresPointer(bool ignores) {
    if (ignoresPointer() == ignores)
        return;
    setFlag(Qt::WindowTransparentForInput, ignores);
    emit ignoresPointerChanged();
}

void OverlayWindow::bringForward(QWindow *window) {
#ifdef Q_OS_WIN
    if (hasNativeWindows()) {
        // Windows only lets the program with the latest input come forward.
        WindowsInput::Sequence().nothing().send();
        SetForegroundWindow(handleOf(window));
    }
#endif
    window->requestActivate();
}

bool OverlayWindow::moveToScreenOf(const QRect &area) {
    QScreen *wanted = area.isEmpty() ? nullptr : QGuiApplication::screenAt(area.center());
    if (!wanted || wanted == screen())
        return true;
    if (isVisible())
        return false;
    setScreen(wanted);
#ifdef CLIPPIE_LINUX_DESKTOP
    if (auto *layer = layerWindow(this))
        layer->setScreen(wanted);
#endif
    return true;
}

#ifdef Q_OS_WIN
void OverlayWindow::takeKeyboard() {
    if (!hasNativeWindows())
        return;
    m_previousWindow = reinterpret_cast<quintptr>(GetForegroundWindow());
    updateStacking();
    bringForward(this);
}

void OverlayWindow::returnKeyboard() {
    const auto previous = reinterpret_cast<HWND>(std::exchange(m_previousWindow, 0));
    // After switching to another app, that one keeps the keyboard.
    if (hasNativeWindows() && previous && IsWindow(previous) && GetForegroundWindow() == handleOf(this))
        SetForegroundWindow(previous);
}

void OverlayWindow::watchFullscreenApps() {
    if (m_coversScreen || !isVisible() || !hasNativeWindows())
        return;
    if (m_watchesFullscreen) {
        // Shown again, it starts on top, also over a video that fills the screen.
        QMetaObject::invokeMethod(this, &OverlayWindow::updateStacking, Qt::QueuedConnection);
        return;
    }
    // Registers for the notice only; without ABM_SETPOS no screen space is reserved.
    APPBARDATA bar{};
    bar.cbSize = sizeof bar;
    bar.hWnd = handleOf(this);
    bar.uCallbackMessage = FullscreenMessage;
    m_watchesFullscreen = SHAppBarMessage(ABM_NEW, &bar);
    // An app may fill the screen already, and that is not reported again.
    QMetaObject::invokeMethod(this, &OverlayWindow::updateStacking, Qt::QueuedConnection);
}

void OverlayWindow::updateStacking() {
    const HWND place = !m_grabsKeyboard && isFullscreenAppActive() ? HWND_BOTTOM : HWND_TOPMOST;
    SetWindowPos(handleOf(this), place, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

bool OverlayWindow::nativeEvent(const QByteArray &type, void *message, qintptr *result) {
    const auto *received = static_cast<const MSG *>(message);
    if (received->message == FullscreenMessage && received->wParam == ABN_FULLSCREENAPP) {
        updateStacking();
        // Windows can report the end while the app still fills the screen, and it
        // reports it only once. Without a second look the bar would stay behind.
        if (!received->lParam)
            m_checkStacking.start();
        return true;
    }
    return QQuickWindow::nativeEvent(type, message, result);
}
#else
void OverlayWindow::takeKeyboard() {
#ifdef CLIPPIE_LINUX_DESKTOP
    if (GnomeShell *shell = gnomeShell()) {
        shell->giveKeyboardTo(this);
        raise();
    }
#endif
}

void OverlayWindow::returnKeyboard() {
#ifdef CLIPPIE_LINUX_DESKTOP
    if (GnomeShell *shell = gnomeShell())
        shell->takeKeyboardFrom(this);
#endif
}

void OverlayWindow::watchFullscreenApps() {}
void OverlayWindow::updateStacking() {}
bool OverlayWindow::nativeEvent(const QByteArray &type, void *message, qintptr *result) {
    return QQuickWindow::nativeEvent(type, message, result);
}
#endif
