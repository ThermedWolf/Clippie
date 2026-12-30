#pragma once

#include <QByteArray>
#include <optional>

// Images on the clipboard of Windows. Qt would decode them itself, a PNG even in whatever
// format its data looks like, before Clippie can check anything.
namespace WindowsClipboard {

struct CopiedImage {
    enum Format { Png, Dib };
    Format format;
    QByteArray data; // Empty when it is too large or cannot be read.
};

// Nothing when there is no image.
std::optional<CopiedImage> image();

} // namespace WindowsClipboard
