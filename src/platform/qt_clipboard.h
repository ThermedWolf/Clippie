#pragma once

#include "clipboard_reader.h"

// The clipboard as Qt has it: on Windows, and in tests. The app that copied holds all of
// it in memory there, so it cannot send data without end.
class QtClipboard : public ClipboardReader {
    Q_OBJECT

public:
    explicit QtClipboard(QObject *parent = nullptr);
    void read(QClipboard::Mode mode, const CopyReader::Wants &wants) override;

private:
    using Check = std::function<std::optional<ClipImage>()>;
    void checkImage(QClipboard::Mode mode, const Check &check);

    // Counts the requests, so an image that is ready after a newer copy is dropped.
    int m_request = 0;
};
