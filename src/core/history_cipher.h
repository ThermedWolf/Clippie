#pragma once

#include <QByteArray>
#include <optional>

// AES-256-GCM for the saved copies, so the history file says nothing without its key.
class HistoryCipher {
public:
    static constexpr int KeyLength = 32;

    explicit HistoryCipher(const QByteArray &key) : m_key(key) {}

    // The nonce, the encrypted text and the tag; empty when it fails.
    QByteArray encrypt(const QByteArray &plain) const;
    // Nothing when the key is another one or the data was changed.
    std::optional<QByteArray> decrypt(const QByteArray &sealed) const;
    // The same for the same text, to find a copy again. Keyed, so nobody without the
    // key can test whether a guessed text is in the history.
    QByteArray hash(const QByteArray &plain) const;

private:
    QByteArray m_key;
};
