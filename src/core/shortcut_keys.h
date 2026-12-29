#pragma once

#include <QString>

// The keys that can open the history or the bar, together with the held ones.
// Each has one name, which is what the settings save. 1 to 9 are not among them:
// they paste. Neither are the function keys, since Ctrl+Alt+F1 leaves a Linux desktop.
namespace ShortcutKeys {

// The name as the settings save it, or empty for a key that cannot be used.
QString canonical(const QString &name);
// The name of a Qt::Key, or empty.
QString fromQt(int key);
// The name of a key in a Hyprland binding, which has a name or a keycode, or empty.
QString fromHyprland(const QString &key, int keycode);

// What the user reads. "Space" still needs a translation.
QString label(const QString &name);
// How a Hyprland binding names it.
QString hyprlandKey(const QString &name);
// How a shortcut on GNOME names it, and one of the digits that paste.
QString gnomeKey(const QString &name);
QString gnomeDigit(int digit);
// Its virtual key on Windows.
int windowsKey(const QString &name);

} // namespace ShortcutKeys
