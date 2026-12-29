#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <optional>

// Which keys type a text. Hyprland can press them itself, with only the modifiers it
// is told, so what the user still holds makes no difference.
namespace HyprlandKeys {

struct Stroke {
    int keycode = 0;
    QByteArray modifiers; // As Hyprland calls them, such as "SHIFT MOD5".

    bool operator==(const Stroke &) const = default;
};

// The keymap in which the active window reads its keys, or empty without a keyboard.
QByteArray currentKeymap();

// Nothing when one of the letters is not on the keyboard, such as an emoji.
std::optional<QList<Stroke>> strokesFor(const QString &text, const QByteArray &keymap);

} // namespace HyprlandKeys
