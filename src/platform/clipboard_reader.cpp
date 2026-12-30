#include "clipboard_reader.h"

#include <QGuiApplication>

#include "qt_clipboard.h"
#ifdef CLIPPIE_LINUX_DESKTOP
#include "wayland_clipboard.h"
#include "x11_clipboard.h"
#endif

std::unique_ptr<ClipboardReader> ClipboardReader::create() {
#ifdef CLIPPIE_LINUX_DESKTOP
    if (QGuiApplication::platformName() == u"xcb")
        return std::make_unique<X11Clipboard>();
    if (QGuiApplication::platformName().startsWith(u"wayland")) {
        if (auto wayland = WaylandClipboard::connect())
            return wayland;
        qWarning("clipboard: this desktop does not let Clippie follow the clipboard in the background");
    }
#endif
    return std::make_unique<QtClipboard>();
}
