#include "windows_clipboard.h"

#include <QScopeGuard>
#include <cstdlib>
#include <windows.h>

#include "clip_image.h"

namespace {

// Pixels, with the size in front.
bool pixelsFit(HANDLE data) {
    if (!data || GlobalSize(data) < sizeof(BITMAPINFOHEADER))
        return false;
    const auto *header = static_cast<const BITMAPINFOHEADER *>(GlobalLock(data));
    if (!header)
        return false;
    // The height is negative when the rows go from top to bottom.
    const QSize size(int(header->biWidth), std::abs(int(header->biHeight)));
    GlobalUnlock(data);
    return ClipImage::fits(size);
}

} // namespace

bool WindowsClipboard::imageFits() {
    if (!OpenClipboard(nullptr))
        return false;
    const auto close = qScopeGuard([] { CloseClipboard(); });
    // Windows makes these from each other, and from CF_BITMAP.
    if (IsClipboardFormatAvailable(CF_DIBV5))
        return pixelsFit(GetClipboardData(CF_DIBV5));
    if (IsClipboardFormatAvailable(CF_DIB))
        return pixelsFit(GetClipboardData(CF_DIB));
    // Qt itself refuses to decode a PNG that needs too much memory.
    const HANDLE png = GetClipboardData(RegisterClipboardFormatW(L"PNG"));
    return png && GlobalSize(png) <= SIZE_T(ClipImage::MaxBytes);
}
