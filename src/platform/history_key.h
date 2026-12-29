#pragma once

#include <QByteArray>
#include <QString>
#include <optional>

// The key of the saved history, kept by the system for this user: in the keyring on
// Linux, in a file in `folder` that only this Windows account can unlock on Windows.
// Nothing when it cannot be reached. A new key is made only when `mayCreate` is set.
std::optional<QByteArray> historyKey(const QString &folder, bool mayCreate);
