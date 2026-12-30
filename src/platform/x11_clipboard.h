#pragma once

#include <QThreadPool>
#include <array>
#include <atomic>

#include "clipboard_reader.h"

// The clipboard on X11, which Clippie uses on GNOME. Qt tells when it changes. It is read
// over a connection of its own on another thread: Qt would read without any limit.
class X11Clipboard : public ClipboardReader {
    Q_OBJECT

public:
    explicit X11Clipboard(QObject *parent = nullptr);
    ~X11Clipboard() override;

    void read(QClipboard::Mode mode, const CopyReader::Wants &wants) override;

private:
    // The number of the last change or request for each clipboard. One that is not the
    // last any more stops.
    std::array<std::atomic<int>, 2> m_last{};
    QThreadPool m_thread;
};
