#include "windows_clipboard.h"

#include <windows.h>

#include "clip_image.h"

namespace {

// Only one program at a time can have the clipboard open, mostly for a moment.
class OpenedClipboard {
public:
    OpenedClipboard() {
        for (int attempt = 0; attempt < 10 && !(m_isOpen = OpenClipboard(nullptr)); ++attempt)
            Sleep(10);
    }
    ~OpenedClipboard() {
        if (m_isOpen)
            CloseClipboard();
    }
    Q_DISABLE_COPY_MOVE(OpenedClipboard)

    QByteArray read(UINT format, qsizetype limit) const {
        const HANDLE data = m_isOpen ? GetClipboardData(format) : nullptr;
        const SIZE_T size = data ? GlobalSize(data) : 0;
        if (size == 0 || size > SIZE_T(limit))
            return {};
        const void *bytes = GlobalLock(data);
        if (!bytes)
            return {};
        const QByteArray copy(static_cast<const char *>(bytes), qsizetype(size));
        GlobalUnlock(data);
        return copy;
    }

    // Windows makes the kinds of pixels from each other, and lists what the app gave first.
    // One that Windows made can say that every pixel is transparent.
    UINT givenDib() const {
        UINT format = 0;
        while (m_isOpen && (format = EnumClipboardFormats(format)))
            if (format == CF_DIBV5 || format == CF_DIB || format == CF_BITMAP)
                return format == CF_DIBV5 ? CF_DIBV5 : CF_DIB;
        return CF_DIB;
    }

private:
    bool m_isOpen = false;
};

} // namespace

std::optional<WindowsClipboard::CopiedImage> WindowsClipboard::image() {
    const UINT png = RegisterClipboardFormatW(L"PNG");
    if (IsClipboardFormatAvailable(png))
        return CopiedImage{CopiedImage::Png, OpenedClipboard().read(png, ClipImage::MaxBytes)};
    if (!IsClipboardFormatAvailable(CF_DIB))
        return std::nullopt;
    const OpenedClipboard clipboard;
    return CopiedImage{CopiedImage::Dib, clipboard.read(clipboard.givenDib(), ClipImage::MaxDibBytes)};
}
