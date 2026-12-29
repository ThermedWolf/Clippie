#include "shortcut_keys.h"

#include <Qt>
#include <algorithm>
#include <iterator>

namespace {

struct NamedKey {
    const char *name;
    const char *label;
    Qt::Key qtKey;
    int windowsKey;
    int keycode; // On Linux.
    // How a Hyprland config may name it, apart from `name`.
    const char *otherName = nullptr;
};

constexpr NamedKey NamedKeys[]{
    {"Left", "←", Qt::Key_Left, 0x25, 113},
    {"Up", "↑", Qt::Key_Up, 0x26, 111},
    {"Right", "→", Qt::Key_Right, 0x27, 114},
    {"Down", "↓", Qt::Key_Down, 0x28, 116},
    {"Space", "Space", Qt::Key_Space, 0x20, 65},
    {"Enter", "Enter", Qt::Key_Return, 0x0D, 36, "Return"},
    {"Backspace", "Backspace", Qt::Key_Backspace, 0x08, 22},
    {"Insert", "Insert", Qt::Key_Insert, 0x2D, 118},
    {"Home", "Home", Qt::Key_Home, 0x24, 110},
    {"End", "End", Qt::Key_End, 0x23, 115},
    {"Page_Up", "Page Up", Qt::Key_PageUp, 0x21, 112, "Prior"},
    {"Page_Down", "Page Down", Qt::Key_PageDown, 0x22, 117, "Next"},
    {"0", "0", Qt::Key_0, '0', 19},
};

template <typename Matches> const NamedKey *find(Matches matches) {
    const auto *found = std::find_if(std::begin(NamedKeys), std::end(NamedKeys), matches);
    return found == std::end(NamedKeys) ? nullptr : found;
}

const NamedKey *named(const QString &name) {
    return find([&](const NamedKey &key) { return name.compare(QLatin1String(key.name), Qt::CaseInsensitive) == 0; });
}

QString nameOf(const NamedKey *key) {
    return key ? QString::fromLatin1(key->name) : QString();
}

} // namespace

QString ShortcutKeys::canonical(const QString &name) {
    const QString upper = name.toUpper();
    if (upper.size() == 1 && upper.at(0) >= u'A' && upper.at(0) <= u'Z')
        return upper;
    return nameOf(named(name));
}

QString ShortcutKeys::fromQt(int key) {
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return QChar(key); // Qt numbers the letters as they are.
    return nameOf(find([key](const NamedKey &known) { return known.qtKey == key; }));
}

QString ShortcutKeys::fromHyprland(const QString &key, int keycode) {
    const auto *known = find([&](const NamedKey &candidate) {
        return candidate.keycode == keycode
            || (candidate.otherName && key.compare(QLatin1String(candidate.otherName), Qt::CaseInsensitive) == 0);
    });
    return known ? nameOf(known) : canonical(key);
}

QString ShortcutKeys::label(const QString &name) {
    const NamedKey *key = named(name);
    return key ? QString::fromUtf8(key->label) : name;
}

// By place on the keyboard, since Shift changes what some of these keys mean.
QString ShortcutKeys::hyprlandKey(const QString &name) {
    const NamedKey *key = named(name);
    return key ? QStringLiteral("code:%1").arg(key->keycode) : name;
}

namespace {
QString gnomeKeycode(int keycode) {
    return QStringLiteral("0x%1").arg(keycode, 2, 16, QLatin1Char('0'));
}
} // namespace

QString ShortcutKeys::gnomeKey(const QString &name) {
    const NamedKey *key = named(name);
    return key ? gnomeKeycode(key->keycode) : name.toLower();
}

QString ShortcutKeys::gnomeDigit(int digit) {
    constexpr int BeforeFirstDigit = 9;
    return gnomeKeycode(BeforeFirstDigit + digit);
}

int ShortcutKeys::windowsKey(const QString &name) {
    if (const NamedKey *key = named(name))
        return key->windowsKey;
    return name.isEmpty() ? 0 : name.at(0).unicode(); // Windows numbers the letters as they are.
}
