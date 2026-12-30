#pragma once

#ifdef CLIPPIE_LINUX_DESKTOP
// Wayland only tells the focused window about the clipboard. KDE's wrapper uses
// the data-control protocol, which works in the background, and falls back to
// QClipboard elsewhere. It reads without any limit and on the main thread, so on Linux
// Clippie only writes with it, and reads with a ClipboardReader.
#include <KSystemClipboard>
#else
#include <QClipboard>
#include <QGuiApplication>
#endif

inline auto *systemClipboard() {
#ifdef CLIPPIE_LINUX_DESKTOP
    return KSystemClipboard::instance();
#else
    return QGuiApplication::clipboard();
#endif
}
