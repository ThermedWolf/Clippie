#include "windows_input.h"

#include <QStringList>
#include <optional>

namespace WindowsInput {
namespace {

struct HandleCloser {
    HANDLE handle = nullptr;
    ~HandleCloser() {
        if (handle)
            CloseHandle(handle);
    }
};

bool isExtendedKey(int virtualKey) {
    static const QList<int> keys{VK_INSERT, VK_RCONTROL, VK_RMENU, VK_LWIN, VK_RWIN};
    return keys.contains(virtualKey);
}

QString classOf(HWND window) {
    wchar_t name[256];
    return QString::fromWCharArray(name, GetClassNameW(window, name, int(std::size(name))));
}

ActiveApp::Kind kindOf(const QString &windowClass) {
    static const QStringList shell{"Progman", "WorkerW", "Shell_TrayWnd", "Shell_SecondaryTrayWnd"};
    static const QStringList terminals{"CASCADIA_HOSTING_WINDOW_CLASS", "org.wezfurlong.wezterm", "Alacritty",
                                       "VirtualConsoleClass", "com.mitchellh.ghostty"};
    // These only know the older keys, with Insert.
    static const QStringList oldTerminals{"ConsoleWindowClass", "mintty", "PuTTY"};
    if (shell.contains(windowClass))
        return ActiveApp::Kind::None;
    if (terminals.contains(windowClass))
        return ActiveApp::Kind::Terminal;
    return oldTerminals.contains(windowClass) ? ActiveApp::Kind::OldTerminal : ActiveApp::Kind::Ordinary;
}

// How much Windows trusts a process: administrators' programs rank higher.
std::optional<DWORD> integrityOf(HANDLE process) {
    HandleCloser token;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token.handle))
        return std::nullopt;
    alignas(TOKEN_MANDATORY_LABEL) BYTE buffer[128];
    DWORD size = 0;
    if (!GetTokenInformation(token.handle, TokenIntegrityLevel, buffer, sizeof buffer, &size))
        return std::nullopt;
    const PSID level = reinterpret_cast<TOKEN_MANDATORY_LABEL *>(buffer)->Label.Sid;
    return *GetSidSubAuthority(level, DWORD(*GetSidSubAuthorityCount(level) - 1));
}

bool isOutOfReach(HWND window) {
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    const HandleCloser process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId)};
    const auto theirs = process.handle ? integrityOf(process.handle) : std::nullopt;
    const auto ours = integrityOf(GetCurrentProcess());
    // Windows refuses to tell about processes that rank higher than ours.
    return !theirs || !ours || *theirs > *ours;
}

} // namespace

Sequence &Sequence::key(int virtualKey, DWORD flags) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = WORD(virtualKey);
    input.ki.wScan = WORD(MapVirtualKeyW(UINT(virtualKey), MAPVK_VK_TO_VSC));
    input.ki.dwFlags = flags | (isExtendedKey(virtualKey) ? KEYEVENTF_EXTENDEDKEY : 0);
    input.ki.dwExtraInfo = Marker;
    m_inputs << input;
    return *this;
}

Sequence &Sequence::character(QChar character) {
    for (const DWORD flags : {DWORD(0), DWORD(KEYEVENTF_KEYUP)}) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wScan = character.unicode();
        input.ki.dwFlags = KEYEVENTF_UNICODE | flags;
        input.ki.dwExtraInfo = Marker;
        m_inputs << input;
    }
    return *this;
}

Sequence &Sequence::pressLeftButton() {
    INPUT input{};
    input.type = INPUT_MOUSE;
    // Sent input names the physical button, which left-handed users may have swapped.
    input.mi.dwFlags = GetSystemMetrics(SM_SWAPBUTTON) ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN;
    input.mi.dwExtraInfo = Marker;
    m_inputs << input;
    return *this;
}

Sequence &Sequence::nothing() {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwExtraInfo = Marker;
    m_inputs << input;
    return *this;
}

bool Sequence::send() {
    return SendInput(UINT(m_inputs.size()), m_inputs.data(), sizeof(INPUT)) == UINT(m_inputs.size());
}

ActiveApp activeApp() {
    ActiveApp app;
    app.window = GetForegroundWindow();
    if (!app.window)
        return app;
    app.kind = kindOf(classOf(app.window));
    app.outOfReach = isOutOfReach(app.window);
    return app;
}

void releaseModifiers() {
    Sequence sequence;
    sequence.tapUnusedKey();
    bool anyHeld = false;
    for (const int key : {VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU, VK_LSHIFT, VK_RSHIFT, VK_LWIN, VK_RWIN}) {
        if (GetAsyncKeyState(key) & 0x8000) {
            sequence.release(key);
            anyHeld = true;
        }
    }
    if (anyHeld)
        sequence.send();
}

bool copySelection(const ActiveApp &app) {
    Sequence keys;
    switch (app.kind) {
    case ActiveApp::Kind::None:
        return false;
    case ActiveApp::Kind::Ordinary:
        keys.press(VK_LCONTROL).tap('C').release(VK_LCONTROL);
        break;
    // Plain Ctrl+C would stop the running program when nothing is selected.
    case ActiveApp::Kind::Terminal:
        keys.press(VK_LCONTROL).press(VK_LSHIFT).tap('C').release(VK_LSHIFT).release(VK_LCONTROL);
        break;
    case ActiveApp::Kind::OldTerminal:
        keys.press(VK_LCONTROL).tap(VK_INSERT).release(VK_LCONTROL);
        break;
    }
    return !app.outOfReach && keys.send();
}

bool pasteClipboard(const ActiveApp &app) {
    Sequence keys;
    switch (app.kind) {
    case ActiveApp::Kind::None:
        return false;
    case ActiveApp::Kind::Ordinary:
        keys.press(VK_LCONTROL).tap('V').release(VK_LCONTROL);
        break;
    case ActiveApp::Kind::Terminal:
        keys.press(VK_LCONTROL).press(VK_LSHIFT).tap('V').release(VK_LSHIFT).release(VK_LCONTROL);
        break;
    case ActiveApp::Kind::OldTerminal:
        keys.press(VK_LSHIFT).tap(VK_INSERT).release(VK_LSHIFT);
        break;
    }
    return !app.outOfReach && keys.send();
}

} // namespace WindowsInput
