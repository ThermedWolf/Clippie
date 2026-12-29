#include "terminal_names.h"

#include <algorithm>

const QStringList &TerminalNames::all() {
    static const QStringList names{"foot", "kitty", "alacritty", "ghostty", "wezterm", "konsole", "terminal", "xterm", "ptyxis"};
    return names;
}

bool TerminalNames::isTerminal(const QString &windowClass) {
    return std::ranges::any_of(all(), [&](const QString &name) { return windowClass.contains(name, Qt::CaseInsensitive); });
}
