#include "overlay_window.h"

#include <QGuiApplication>

#ifdef CLIPPIE_LINUX_DESKTOP
#include <LayerShellQt/window.h>
#endif

namespace {

#ifdef CLIPPIE_LINUX_DESKTOP
using LayerWindow = LayerShellQt::Window;

// Null on X11 and in the offscreen tests, which have no layer shell.
LayerWindow *layerWindow(QWindow *window) {
    return QGuiApplication::platformName().startsWith(QLatin1String("wayland")) ? LayerWindow::get(window) : nullptr;
}
#endif

} // namespace

OverlayWindow::OverlayWindow(QWindow *parent) : QQuickWindow(parent) {
    setColor(Qt::transparent);
    setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
#ifdef CLIPPIE_LINUX_DESKTOP
    if (auto *layer = layerWindow(this)) {
        layer->setScope(QStringLiteral("clippie"));
        layer->setLayer(LayerWindow::LayerTop);
        layer->setAnchors(LayerWindow::AnchorTop);
        // Zero keeps clear of panels without reserving space for the bar itself.
        layer->setExclusiveZone(0);
        layer->setKeyboardInteractivity(LayerWindow::KeyboardInteractivityNone);
    }
#endif
}

void OverlayWindow::setInputArea(const QRect &area) {
    if (m_inputArea == area)
        return;
    m_inputArea = area;
    setMask(area.isEmpty() ? QRegion() : QRegion(area));
    emit inputAreaChanged();
}

void OverlayWindow::setGrabsKeyboard(bool grabs) {
    if (m_grabsKeyboard == grabs)
        return;
    m_grabsKeyboard = grabs;
    setFlag(Qt::WindowDoesNotAcceptFocus, !grabs);
#ifdef CLIPPIE_LINUX_DESKTOP
    if (auto *layer = layerWindow(this)) {
        layer->setLayer(grabs ? LayerWindow::LayerOverlay : LayerWindow::LayerTop);
        layer->setKeyboardInteractivity(grabs ? LayerWindow::KeyboardInteractivityExclusive
                                              : LayerWindow::KeyboardInteractivityNone);
    }
#endif
    // Layer changes are only applied with the next frame, which an idle window never draws.
    update();
    emit grabsKeyboardChanged();
}

void OverlayWindow::setCoversScreen(bool covers) {
    if (m_coversScreen == covers)
        return;
    m_coversScreen = covers;
#ifdef CLIPPIE_LINUX_DESKTOP
    if (auto *layer = layerWindow(this)) {
        LayerWindow::Anchors anchors = LayerWindow::AnchorTop;
        if (covers)
            anchors |= LayerWindow::Anchors(LayerWindow::AnchorBottom) | LayerWindow::AnchorLeft | LayerWindow::AnchorRight;
        layer->setAnchors(anchors);
        layer->setExclusiveZone(covers ? -1 : 0);
    }
#endif
    emit coversScreenChanged();
}

void OverlayWindow::setIgnoresPointer(bool ignores) {
    if (ignoresPointer() == ignores)
        return;
    setFlag(Qt::WindowTransparentForInput, ignores);
    emit ignoresPointerChanged();
}
