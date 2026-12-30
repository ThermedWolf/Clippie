#include "windows_shortcuts.h"

#include <QCursor>
#include <QGuiApplication>
#include <QHash>
#include <QMutex>
#include <QScreen>
#include <QSet>
#include <QStyleHints>
#include <algorithm>
#include <cstdlib>
#include <future>
#include <thread>
#include <utility>

#include "chord_tracker.h"
#include "shortcut_keys.h"
#include "windows_input.h"

namespace {

struct ModifierKey {
    int virtualKey;
    ChordTracker::Modifier modifier;
};
constexpr ModifierKey ModifierKeys[]{
    {VK_LWIN, ChordTracker::Super},    {VK_RWIN, ChordTracker::Super},  {VK_LCONTROL, ChordTracker::Ctrl},
    {VK_RCONTROL, ChordTracker::Ctrl}, {VK_LMENU, ChordTracker::Alt},   {VK_RMENU, ChordTracker::AltGr},
    {VK_LSHIFT, ChordTracker::Shift},  {VK_RSHIFT, ChordTracker::Shift},
};

// Keyboards with AltGr send a left Ctrl along with it, marked by this bit.
constexpr DWORD AltGrControlBit = 0x200;

ChordTracker::Modifier modifierOf(int virtualKey) {
    for (const ModifierKey &key : ModifierKeys)
        if (key.virtualKey == virtualKey)
            return key.modifier;
    return ChordTracker::Modifier(0);
}

ChordTracker::Modifiers modifiersFrom(const QStringList &names) {
    static const QHash<QString, ChordTracker::Modifier> known{{"SUPER", ChordTracker::Super},
                                                              {"CTRL", ChordTracker::Ctrl},
                                                              {"ALT", ChordTracker::Alt},
                                                              {"SHIFT", ChordTracker::Shift}};
    ChordTracker::Modifiers modifiers;
    for (const QString &name : names)
        modifiers |= known.value(name);
    return modifiers;
}

UINT hotkeyModifiers(ChordTracker::Modifiers modifiers) {
    return (modifiers & ChordTracker::Super ? MOD_WIN : 0) | (modifiers & ChordTracker::Ctrl ? MOD_CONTROL : 0)
         | (modifiers & ChordTracker::Alt ? MOD_ALT : 0) | (modifiers & ChordTracker::Shift ? MOD_SHIFT : 0);
}

// Windows has no list of hotkeys, but it refuses one that is already in use.
bool isUsedElsewhere(ChordTracker::Modifiers modifiers, int key) {
    constexpr int ProbeId = 1;
    if (!RegisterHotKey(nullptr, ProbeId, hotkeyModifiers(modifiers), UINT(key)))
        return true;
    UnregisterHotKey(nullptr, ProbeId);
    return false;
}

bool areDown(ChordTracker::Modifiers modifiers) {
    ChordTracker::Modifiers down;
    for (const ModifierKey &key : ModifierKeys)
        if (GetAsyncKeyState(key.virtualKey) & 0x8000)
            down |= key.modifier;
    return (down & modifiers) == modifiers;
}

// Apps show this pointer over text that can be selected.
bool isPointerOverText() {
    CURSORINFO pointer{};
    pointer.cbSize = sizeof pointer;
    return GetCursorInfo(&pointer) && pointer.hCursor == LoadCursorW(nullptr, IDC_IBEAM);
}

// How long a paste may wait to hear where the user types.
constexpr int FieldLimitMs = 100;

// From real pixels to Qt's coordinates. Those start at the same corner of each
// screen as those of Windows, but are scaled from there.
QRect onDesktop(const QRect &real) {
    const auto screens = QGuiApplication::screens();
    for (const QScreen *screen : screens) {
        const QPoint corner = screen->geometry().topLeft();
        const qreal scale = screen->devicePixelRatio();
        if (QRect(corner, screen->geometry().size() * scale).contains(real.center()))
            return QRect(corner + (real.topLeft() - corner) / scale, (real.size() / scale).expandedTo({1, 1}));
    }
    return {};
}

QRect activeWindowArea() {
    const auto app = WindowsInput::activeApp();
    RECT window{};
    if (app.kind == WindowsInput::ActiveApp::Kind::None || !GetWindowRect(app.window, &window))
        return {};
    return onDesktop(QRect(QPoint(window.left, window.top), QPoint(window.right - 1, window.bottom - 1)));
}

} // namespace

// Runs on a thread of its own: Windows holds back every key and mouse movement
// until a hook has answered, so it must never wait for the interface.
class WindowsShortcuts::Hooks {
public:
    explicit Hooks(WindowsShortcuts &owner) : m_owner(owner) {
        s_active = this;
        std::promise<DWORD> started;
        auto threadId = started.get_future();
        m_thread = std::thread([this, started = std::move(started)]() mutable { run(started); });
        m_threadId = threadId.get();
    }

    ~Hooks() {
        PostThreadMessageW(m_threadId, WM_QUIT, 0, 0);
        m_thread.join();
        s_active = nullptr;
    }

    bool installed() const { return m_keyboard != nullptr; }

    void setKeys(ChordTracker::Modifiers chord, int historyKey, int barKey, const QSet<int> &taken) {
        const QMutexLocker locker(&m_mutex);
        m_tracker.setKeys(chord, historyKey, barKey, taken);
    }

    void setShareKeys(ChordTracker::Modifiers chord, const QSet<int> &taken) {
        const QMutexLocker locker(&m_mutex);
        m_tracker.setShareKeys(chord, taken);
    }

    void setCaughtArrows(Qt::Edges arrows) {
        const QMutexLocker locker(&m_mutex);
        m_tracker.setCaughtArrows(arrows);
    }

    // The mouse hook has to be added on the hooks' own thread.
    void setEveryDrag(bool every) { PostThreadMessageW(m_threadId, EveryDragMessage, every, 0); }

private:
    static constexpr UINT EveryDragMessage = WM_APP;
    // In real pixels. Below it, a press still looks like a click.
    static constexpr int ShortestDrag = 8;
    // When a hidden modifier never seems to go up, such as after locking the screen,
    // it is forgotten.
    static constexpr qint64 LongestHiddenMs = 10000;

    void run(std::promise<DWORD> &started) {
        // Creates this thread's message queue, so a quit message always arrives.
        MSG message;
        PeekMessageW(&message, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
        m_keyboard = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardHook, GetModuleHandleW(nullptr), 0);
        started.set_value(GetCurrentThreadId());
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            if (!message.hwnd && message.message == EveryDragMessage) {
                const QMutexLocker locker(&m_mutex);
                m_everyDrag = message.wParam;
                m_plainDrag = false;
                watchMouse(held());
            }
            DispatchMessageW(&message);
        }
        if (m_mouse)
            UnhookWindowsHookEx(m_mouse);
        if (m_keyboard)
            UnhookWindowsHookEx(m_keyboard);
    }

    static LRESULT CALLBACK keyboardHook(int code, WPARAM message, LPARAM data) {
        const auto &info = *reinterpret_cast<const KBDLLHOOKSTRUCT *>(data);
        if (code == HC_ACTION && info.dwExtraInfo != WindowsInput::Marker && s_active->swallowsKey(message, info))
            return 1;
        return CallNextHookEx(nullptr, code, message, data);
    }

    static LRESULT CALLBACK mouseHook(int code, WPARAM message, LPARAM data) {
        const auto &info = *reinterpret_cast<const MSLLHOOKSTRUCT *>(data);
        if (code == HC_ACTION && info.dwExtraInfo != WindowsInput::Marker)
            s_active->watchButton(message, info.pt);
        return CallNextHookEx(nullptr, code, message, data);
    }

    bool swallowsKey(WPARAM message, const KBDLLHOOKSTRUCT &info) {
        const int key = int(info.vkCode);
        const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
        if (key == VK_LCONTROL && (info.scanCode & AltGrControlBit))
            return false;
        QMutexLocker locker(&m_mutex);
        if (modifierOf(key))
            return swallowsModifier(key, down);
        if (!down)
            return m_tracker.release(key);
        // This still tells how the key was before this event.
        const auto outcome = m_tracker.press(key, held(), isDown(key));
        const bool chordHeld = m_heldKeys == Held::ShortcutKeys;
        // The text comes at once, and with these keys down its letters would be shortcuts.
        const bool pastes = outcome.action == ChordTracker::Action::Paste;
        WindowsInput::Sequence sequence = pastes ? hideModifiers() : WindowsInput::Sequence();
        locker.unlock(); // See hideModifiers.
        if (outcome.action == ChordTracker::Action::MoveInBar) {
            tellOwner([key](WindowsShortcuts &owner) { owner.reportArrow(key); });
            return true;
        }
        if (pastes)
            sequence.send();
        else if (outcome.action != ChordTracker::Action::None)
            sequence.tapUnusedKey().send();
        if (outcome.action == ChordTracker::Action::OpenBar)
            tellOwner([](WindowsShortcuts &owner) { emit owner.barRequested(); });
        if (outcome.action == ChordTracker::Action::OpenHistory)
            tellOwner([](WindowsShortcuts &owner) { emit owner.historyRequested(); });
        if (outcome.action == ChordTracker::Action::Share)
            tellOwner([index = key - '1'](WindowsShortcuts &owner) { emit owner.shareRequested(index); });
        if (pastes)
            tellOwner([index = key - '1'](WindowsShortcuts &owner) { owner.pick(index); });
        else if (chordHeld) // The user knows what to press, or uses another shortcut.
            tellOwner([](WindowsShortcuts &owner) {
                if (!owner.m_holdAnnounced)
                    owner.endHold();
            });
        return outcome.swallow;
    }

    bool swallowsModifier(int key, bool down) {
        bool swallow = false;
        ChordTracker::Modifiers modifiers = held(key);
        if (down) {
            swallow = m_hidden.contains(key); // Only a repeat: the user never let go.
            modifiers |= modifierOf(key);
        } else {
            swallow = m_hidden.remove(key);
        }
        // Windows drops a slow hook without a word. The one that always stays gets
        // renewed here, or dragging would stop working until the next start.
        const Held heldKeys = m_tracker.isChord(modifiers)        ? Held::ShortcutKeys
                              : m_tracker.isShareChord(modifiers) ? Held::ShareKeys
                                                                  : Held::Nothing;
        const bool changed = std::exchange(m_heldKeys, heldKeys) != heldKeys;
        if (changed)
            tellOwner([heldKeys](WindowsShortcuts &owner) { owner.watchHold(heldKeys); });
        if (changed && heldKeys == Held::ShortcutKeys && m_mouse && !m_dragging) {
            UnhookWindowsHookEx(m_mouse);
            m_mouse = nullptr;
        }
        watchMouse(modifiers);
        return swallow;
    }

    void watchButton(WPARAM message, POINT place) {
        QMutexLocker locker(&m_mutex);
        if (message == WM_MOUSEMOVE) {
            watchDrag(place);
            return;
        }
        if (message == WM_LBUTTONUP && m_dragging) {
            m_dragging = false;
            m_hiddenSince = now();
            watchMouse(held());
            const int distance = distanceTo(place);
            tellOwner([distance](WindowsShortcuts &owner) { owner.finishDrag(distance); });
            return;
        }
        if (message == WM_LBUTTONUP && m_plainDrag) {
            m_plainDrag = false;
            tellOwner([](WindowsShortcuts &owner) { emit owner.dragEnded(); });
            // With a modifier held, the copy keys would mean something else.
            if (!held())
                tellOwner([distance = distanceTo(place), overText = m_startedOverText](WindowsShortcuts &owner) {
                    owner.finishPlainDrag(distance, overText);
                });
            return;
        }
        if (message != WM_LBUTTONDOWN)
            return;
        if (m_dragging) { // Its release was missed, for example on the lock screen.
            m_dragging = false;
            m_hidden.clear();
        }
        const ChordTracker::Modifiers modifiers = held();
        const auto outcome = m_tracker.press(ChordTracker::DragKey, modifiers);
        m_plainDrag = m_everyDrag && !modifiers;
        m_dragMoved = false;
        if (m_plainDrag) {
            m_dragStart = place;
            m_startedOverText = isPointerOverText();
            tellOwner([](WindowsShortcuts &owner) { owner.startDrag(); });
        }
        if (outcome.action != ChordTracker::Action::StartDrag)
            return;
        m_dragging = true;
        m_dragStart = place;
        WindowsInput::Sequence release = hideModifiers();
        tellOwner([](WindowsShortcuts &owner) { owner.startDrag(); });
        locker.unlock();
        release.send();
    }

    // Tells once that a press became a drag that is going to copy.
    void watchDrag(POINT place) {
        if (m_dragMoved || !(m_dragging || m_plainDrag) || distanceTo(place) < ShortestDrag)
            return;
        m_dragMoved = true;
        tellOwner([asked = m_dragging, overText = m_startedOverText](WindowsShortcuts &owner) {
            if (asked || owner.plainDragCopies(overText))
                emit owner.dragMoved();
        });
    }

    // Apps give Ctrl or Alt with a drag a meaning of their own, such as selecting
    // a column, and to letters typed with them. So the app is told that the keys went
    // up. A click itself waits for the hook to answer and comes right after, where and
    // when the user made it. The user can go on with the next shortcut meanwhile.
    // Send this without the lock: when the user moves the mouse meanwhile, Windows
    // calls the hook again from within SendInput.
    WindowsInput::Sequence hideModifiers() {
        WindowsInput::Sequence sequence;
        sequence.tapUnusedKey();
        for (const ModifierKey &key : ModifierKeys) {
            if (isDown(key.virtualKey)) {
                sequence.release(key.virtualKey);
                m_hidden << key.virtualKey;
            }
        }
        m_hiddenSince = now();
        return sequence;
    }

    int distanceTo(POINT place) const {
        return std::abs(place.x - m_dragStart.x) + std::abs(place.y - m_dragStart.y);
    }

    void watchMouse(ChordTracker::Modifiers modifiers) {
        const bool watch = m_everyDrag || m_dragging || (m_tracker.usesDrag() && m_tracker.isChord(modifiers));
        if (watch && !m_mouse) {
            m_mouse = SetWindowsHookExW(WH_MOUSE_LL, mouseHook, GetModuleHandleW(nullptr), 0);
        } else if (!watch && m_mouse) {
            UnhookWindowsHookEx(m_mouse);
            m_mouse = nullptr;
        }
    }

    static bool isDown(int virtualKey) { return GetAsyncKeyState(virtualKey) & 0x8000; }
    static qint64 now() { return qint64(GetTickCount64()); }

    // The state comes from Windows on every key, so a release missed on the lock
    // screen cannot leave a modifier stuck.
    ChordTracker::Modifiers held(int except = 0) {
        if (!m_dragging && now() - m_hiddenSince > LongestHiddenMs)
            m_hidden.clear();
        ChordTracker::Modifiers modifiers;
        for (const ModifierKey &key : ModifierKeys)
            if (key.virtualKey != except && (isDown(key.virtualKey) || m_hidden.contains(key.virtualKey)))
                modifiers |= key.modifier;
        return modifiers;
    }

    template <typename Function> void tellOwner(Function function) {
        QMetaObject::invokeMethod(&m_owner, [&owner = m_owner, function] { function(owner); }, Qt::QueuedConnection);
    }

    // Windows passes hooks no context.
    static inline Hooks *s_active = nullptr;

    WindowsShortcuts &m_owner;
    std::thread m_thread;
    DWORD m_threadId = 0;
    HHOOK m_keyboard = nullptr;
    HHOOK m_mouse = nullptr;
    QMutex m_mutex;
    ChordTracker m_tracker;
    bool m_dragging = false;
    bool m_dragMoved = false;
    POINT m_dragStart{};
    // Whether drags without the shortcut keys count, and the one going on now.
    bool m_everyDrag = false;
    Held m_heldKeys = Held::Nothing;
    bool m_plainDrag = false;
    bool m_startedOverText = false;
    // Modifiers the user holds while the app was told they are up.
    QSet<int> m_hidden;
    qint64 m_hiddenSince = 0;
};

WindowsShortcuts::WindowsShortcuts(QObject *parent) : Shortcuts(parent), m_hooks(std::make_unique<Hooks>(*this)) {
    connect(&m_hold, &QTimer::timeout, this, &WindowsShortcuts::checkHold);
    m_fieldLimit.setSingleShot(true);
    m_fieldLimit.setInterval(FieldLimitMs);
    connect(&m_fieldLimit, &QTimer::timeout, this, &WindowsShortcuts::sendPicks);
    connect(&m_finder, &WindowsField::Finder::found, this, [this](int search, const QRect &area) {
        if (search != m_search)
            return;
        m_field = area;
        sendPicks();
    });
}

WindowsShortcuts::~WindowsShortcuts() = default;

void WindowsShortcuts::applyKeys() {
    const auto chord = modifiersFrom(modifiers());
    const int history = ShortcutKeys::windowsKey(historyKey());
    const int bar = ShortcutKeys::windowsKey(barKey());
    QSet<int> taken;
    QStringList takenNames;
    const auto check = [&](int key, const QString &name) {
        if (isUsedElsewhere(chord, key)) {
            taken << key;
            takenNames << name;
        }
    };
    check(history, historyKey());
    check(bar, barKey());
    for (int digit = 1; digit <= PasteShortcuts; ++digit)
        check('0' + digit, QString::number(digit));
    m_hooks->setKeys(chord, history, bar, taken);
    const auto shareChord = modifiersFrom(shareModifiers());
    QSet<int> takenForSharing;
    for (int digit = 1; shareChord && digit <= PasteShortcuts; ++digit) {
        if (isUsedElsewhere(shareChord, '0' + digit)) {
            takenForSharing << '0' + digit;
            takenNames << shareName(digit);
        }
    }
    m_hooks->setShareKeys(shareChord, takenForSharing);
    m_hooks->setEveryDrag(copiesEveryDrag());
    if (m_hooks->installed())
        setTakenKeys(takenNames);
    else
        setProblem(QT_TR_NOOP("Clippie's shortcuts could not be set up."));
}

void WindowsShortcuts::applyArrows() {
    m_hooks->setCaughtArrows(caughtArrows());
}

void WindowsShortcuts::reportArrow(int key) {
    if (key == ChordTracker::LeftKey)
        emit leftPressed();
    else if (key == ChordTracker::RightKey)
        emit rightPressed();
    else if (key == ChordTracker::UpKey)
        emit upPressed();
    else
        emit downPressed();
}

void WindowsShortcuts::watchHold(Held held) {
    endHold();
    m_held = held;
    if (held == Held::Nothing)
        return;
    if (held == Held::ShareKeys) { // Shows at once.
        m_holdAnnounced = true;
        m_hold.start(HoldPointerCheckMs);
        emit shareKeysHeld(activeWindowArea());
        return;
    }
    m_holdStart = QCursor::pos();
    m_hold.start(HoldMs);
    lookForField();
}

void WindowsShortcuts::lookForField() {
    sendPicks(); // Those of the previous time belong to the place found then.
    m_field = {};
    m_search = 0; // An answer still to come is about another window.
    m_searchedWindow = GetForegroundWindow();
    DWORD processId = 0;
    GetWindowThreadProcessId(m_searchedWindow, &processId);
    if (!aimsAtField() || !m_searchedWindow || processId == GetCurrentProcessId())
        return;
    m_searching = true;
    m_search = m_finder.look(m_searchedWindow);
}

// After announcing the hold, this keeps looking whether the pointer moves. The hook
// misses keys that are let go on the lock screen, so it looks at those as well.
// Nothing is dragged with the keys that share, so then the pointer may move.
void WindowsShortcuts::checkHold() {
    const QPoint moved = QCursor::pos() - m_holdStart;
    const bool sharing = m_held == Held::ShareKeys;
    const bool pointerMoved = !sharing && std::max(std::abs(moved.x()), std::abs(moved.y())) > HoldPointerSlack;
    if (pointerMoved || !areDown(modifiersFrom(sharing ? shareModifiers() : modifiers()))) {
        endHold();
        return;
    }
    if (std::exchange(m_holdAnnounced, true))
        return;
    m_hold.start(HoldPointerCheckMs);
    emit keysHeld(activeWindowArea());
}

void WindowsShortcuts::endHold() {
    m_hold.stop();
    if (std::exchange(m_holdAnnounced, false))
        emit keysReleased();
}

void WindowsShortcuts::pick(int index) {
    m_hold.stop();
    m_holdAnnounced = false; // The pop-up closes itself for this.
    m_waitingPicks << index;
    if (!m_searching)
        sendPicks();
    else if (!m_fieldLimit.isActive())
        m_fieldLimit.start();
}

// With the place where the user types, or the whole window when that is not known. A
// window can span two screens, and the pop-up covers only the one with its middle.
void WindowsShortcuts::sendPicks() {
    m_fieldLimit.stop();
    m_searching = false;
    const QList<int> picks = std::exchange(m_waitingPicks, {});
    if (picks.isEmpty())
        return;
    const bool sameWindow = m_searchedWindow == GetForegroundWindow();
    const QRect field = sameWindow && !m_field.isEmpty() ? onDesktop(m_field) : QRect();
    const QRect window = activeWindowArea();
    const bool sameScreen = QGuiApplication::screenAt(field.center()) == QGuiApplication::screenAt(window.center());
    const QRect target = field.isEmpty() || !sameScreen ? window : field;
    for (const int index : picks)
        emit pasteRequested(index, target);
}

void WindowsShortcuts::startDrag() {
    endHold();
    m_dragStart = QCursor::pos();
    emit dragStarted();
}

void WindowsShortcuts::finishDrag(int distance, bool keysHeld) {
    emit dragEnded();
    // A plain click selects nothing, and some editors copy the whole line then.
    // The hook counts real pixels, and Qt scaled ones.
    if (distance >= QGuiApplication::styleHints()->startDragDistance() * qGuiApp->devicePixelRatio())
        emit dragFinished(QRect(m_dragStart, QCursor::pos()).normalized(), keysHeld);
}

// Nobody asked for a copy here, so the copy keys only go where text was selected.
// Elsewhere they would copy the dragged files, or an older selection. Terminals
// that copy with Ctrl+Insert may show another pointer, but do nothing when nothing
// is selected. WezTerm would then empty the clipboard, so it needs the pointer.
bool WindowsShortcuts::plainDragCopies(bool startedOverText) {
    using Kind = WindowsInput::ActiveApp::Kind;
    const Kind app = WindowsInput::activeApp().kind;
    return startedOverText || app == Kind::InsertTerminal || app == Kind::OldTerminal;
}

void WindowsShortcuts::finishPlainDrag(int distance, bool startedOverText) {
    if (plainDragCopies(startedOverText))
        finishDrag(distance, false);
}
