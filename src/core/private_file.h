#pragma once

#include <QString>

// Makes sure `path` exists and that only its owner can read it, before
// anything private is written there. False when that is not possible.
bool createPrivateFile(const QString &path);
