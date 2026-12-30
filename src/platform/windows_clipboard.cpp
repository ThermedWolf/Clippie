#include "windows_clipboard.h"

#include <windows.h>
#include <shlobj.h>

#include <cstring>

#include "clip_image.h"

namespace {

// It is one number, but Windows may round the memory up.
constexpr qsizetype MaxEffectBytes = 64;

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

QStringList WindowsClipboard::pathsIn(const QByteArray &dropped) {
    DROPFILES header;
    if (dropped.size() < qsizetype(sizeof header))
        return {};
    std::memcpy(&header, dropped.constData(), sizeof header);
    // Every app since Windows 2000 gives them as Unicode.
    if (!header.fWide || header.pFiles < sizeof header || header.pFiles > size_t(dropped.size()))
        return {};
    QString names((dropped.size() - qsizetype(header.pFiles)) / qsizetype(sizeof(QChar)), Qt::Uninitialized);
    std::memcpy(names.data(), dropped.constData() + header.pFiles, size_t(names.size()) * sizeof(QChar));
    // Each name ends with a zero, and an empty one ends the list.
    QStringList paths;
    for (qsizetype start = 0, end; (end = names.indexOf(QChar(0), start)) > start; start = end + 1)
        paths << names.sliced(start, end - start).replace(u'\\', u'/');
    return paths;
}

std::optional<WindowsClipboard::CopiedFiles> WindowsClipboard::files() {
    if (!IsClipboardFormatAvailable(CF_HDROP))
        return std::nullopt;
    const OpenedClipboard clipboard;
    const auto files = ClipFiles::fromPaths(pathsIn(clipboard.read(CF_HDROP, ClipFiles::MaxListBytes)));
    if (!files)
        return std::nullopt;
    const QByteArray effect = clipboard.read(RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT), MaxEffectBytes);
    return CopiedFiles{*files, !effect.isEmpty() && (effect.at(0) & (DROPEFFECT_MOVE | DROPEFFECT_COPY)) == DROPEFFECT_MOVE};
}

std::optional<WindowsClipboard::CopiedImage> WindowsClipboard::image() {
    const UINT png = RegisterClipboardFormatW(L"PNG");
    if (IsClipboardFormatAvailable(png))
        return CopiedImage{CopiedImage::Png, OpenedClipboard().read(png, ClipImage::MaxBytes)};
    if (!IsClipboardFormatAvailable(CF_DIB))
        return std::nullopt;
    const OpenedClipboard clipboard;
    return CopiedImage{CopiedImage::Dib, clipboard.read(clipboard.givenDib(), ClipImage::MaxDibBytes)};
}
