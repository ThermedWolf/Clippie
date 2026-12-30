#pragma once

#include <QClipboard>
#include <QObject>
#include <memory>

#include "copy_reader.h"

// Watches the clipboard of the system and reads it when asked. Reading can take a while,
// since the app that copied has to hand it over, so found() comes later.
class ClipboardReader : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    // The one for the system Clippie runs on.
    static std::unique_ptr<ClipboardReader> create();

    // Only the last request for each clipboard counts, and only its newest content.
    virtual void read(QClipboard::Mode mode, const CopyReader::Wants &wants) = 0;

signals:
    void changed(QClipboard::Mode mode);
    void found(QClipboard::Mode mode, const FoundCopy &copy);
};
