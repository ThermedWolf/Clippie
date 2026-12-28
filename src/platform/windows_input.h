#pragma once

#include <QList>
#include <QString>
#include <qt_windows.h>

// Keys and clicks Clippie sends to other apps, and what it knows about the app
// that receives them.
namespace WindowsInput {

// Marks our own input, so our shortcuts ignore it.
inline constexpr ULONG_PTR Marker = 0x436C6970;

// Sent in one go: nothing the user presses can end up in between.
class Sequence {
public:
    Sequence &press(int virtualKey) { return key(virtualKey, 0); }
    Sequence &release(int virtualKey) { return key(virtualKey, KEYEVENTF_KEYUP); }
    Sequence &tap(int virtualKey) { return press(virtualKey).release(virtualKey); }
    // Alt or Win pressed on its own opens a menu. This key does nothing, but it
    // does make sure they were not pressed on their own.
    Sequence &tapUnusedKey() { return tap(0xE8); }
    Sequence &character(QChar character);
    // An event that changes nothing. Windows lets the program that sent the
    // latest input bring its window forward.
    Sequence &nothing();
    bool send();

private:
    Sequence &key(int virtualKey, DWORD flags);
    QList<INPUT> m_inputs;
};

struct ActiveApp {
    // WindowsTerminal is Microsoft's own, which has a trap of its own when copying.
    enum class Kind { None, Ordinary, Terminal, WindowsTerminal, OldTerminal };
    HWND window = nullptr;
    Kind kind = Kind::None; // None is the desktop or the taskbar.
    // It runs as administrator and Clippie does not, so Windows drops our keys.
    bool outOfReach = false;
};
ActiveApp activeApp();

// Every modifier the user still holds; typing with them down triggers shortcuts.
void releaseModifiers();
// Harmless keys never stop a program, also not in a terminal inside an ordinary
// app such as an editor. They are not sent while the user holds a modifier.
enum class CopyKeys { Usual, Harmless };
bool copySelection(const ActiveApp &app, CopyKeys keys);
bool pasteClipboard(const ActiveApp &app);

} // namespace WindowsInput
