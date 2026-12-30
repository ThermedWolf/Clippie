#pragma once

#include <QByteArray>
#include <optional>

#include "clip_files.h"

// What Qt would read from the clipboard of Windows without any check: it decodes images
// itself, a PNG even in whatever format its data looks like, and takes every list of files.
namespace WindowsClipboard {

struct CopiedImage {
    enum Format { Png, Dib };
    Format format;
    QByteArray data; // Empty when it is too large or cannot be read.
};

// Nothing when there is no image.
std::optional<CopiedImage> image();

struct CopiedFiles {
    ClipFiles files;
    // They are about to move.
    bool areCut = false;
};

// Nothing when there are none, or one that ClipFiles refuses.
std::optional<CopiedFiles> files();
// The paths in a DROPFILES structure, which an app may have filled in wrong.
QStringList pathsIn(const QByteArray &dropped);

} // namespace WindowsClipboard
