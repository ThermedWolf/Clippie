#pragma once

#include <QStringList>

// Terminals on Linux. Pasting there takes other keys, and a typed line break runs a command.
namespace TerminalNames {

// Parts of the class of their windows, in lower case.
const QStringList &all();
bool isTerminal(const QString &windowClass);

} // namespace TerminalNames
