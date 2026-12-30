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
    using Check = std::function<FoundCopy()>;
    // Runs `check` on another thread, and reports what it gives.
    void report(QClipboard::Mode mode, const Check &check);
    void reportFiles(QClipboard::Mode mode, const ClipFiles &files);

    // Counts the requests, so one that is ready after a newer copy is dropped.
    int m_request = 0;
};
