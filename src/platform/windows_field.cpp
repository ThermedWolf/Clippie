#include "windows_field.h"

#include <objbase.h>
#include <oleauto.h>
#include <shellscalingapi.h>
#include <uiautomation.h>
#include <utility>

using Microsoft::WRL::ComPtr;

namespace WindowsField {
namespace {

// How long an app gets for each answer. A search asks several things, and quitting
// waits for it to end.
constexpr DWORD AnswerLimitMs = 300;

QRect fromWindows(const RECT &area) {
    return QRect(QPoint(area.left, area.top), QPoint(area.right - 1, area.bottom - 1));
}

// Apps may report a place outside their window, such as one that is scrolled away.
QRect partInside(HWND window, const QRect &area) {
    RECT frame{};
    if (area.isEmpty() || !GetWindowRect(window, &frame))
        return {};
    return area.intersected(fromWindows(frame));
}

// Windows scales an old app itself, and then its own coordinates are not real pixels.
bool isScaledByWindows(HWND window) {
    UINT across = 0;
    UINT down = 0;
    const HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    return FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &across, &down)) || GetDpiForWindow(window) != across;
}

QRect firstRectangle(IUIAutomationTextRange *range) {
    SAFEARRAY *list = nullptr;
    if (FAILED(range->GetBoundingRectangles(&list)) || !list)
        return {};
    QRect first;
    LONG last = -1;
    double *numbers = nullptr;
    // Left, top, width and height of each line.
    if (SUCCEEDED(SafeArrayGetUBound(list, 1, &last)) && last >= 3
        && SUCCEEDED(SafeArrayAccessData(list, reinterpret_cast<void **>(&numbers)))) {
        first = QRectF(numbers[0], numbers[1], numbers[2], numbers[3]).toAlignedRect();
        SafeArrayUnaccessData(list);
    }
    SafeArrayDestroy(list);
    return first;
}

ComPtr<IUIAutomationTextRange> cursorIn(IUIAutomationElement *field) {
    ComPtr<IUIAutomationTextRange> cursor;
    ComPtr<IUIAutomationTextPattern2> newer;
    BOOL active = FALSE;
    if (SUCCEEDED(field->GetCurrentPatternAs(UIA_TextPattern2Id, IID_PPV_ARGS(&newer))) && newer
        && SUCCEEDED(newer->GetCaretRange(&active, &cursor)) && cursor)
        return cursor;

    ComPtr<IUIAutomationTextPattern> text;
    ComPtr<IUIAutomationTextRangeArray> selected;
    if (SUCCEEDED(field->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&text))) && text
        && SUCCEEDED(text->GetSelection(&selected)) && selected)
        selected->GetElement(0, &cursor);
    return cursor;
}

QRect cursorArea(IUIAutomationElement *field) {
    const ComPtr<IUIAutomationTextRange> cursor = cursorIn(field);
    if (!cursor)
        return {};
    const QRect area = firstRectangle(cursor.Get());
    if (!area.isEmpty())
        return area;
    // Many apps give no size for a place between two letters, so take one of those.
    return SUCCEEDED(cursor->ExpandToEnclosingUnit(TextUnit_Character)) ? firstRectangle(cursor.Get()) : QRect();
}

bool takesText(IUIAutomationElement *element) {
    CONTROLTYPEID type = 0;
    return SUCCEEDED(element->get_CurrentControlType(&type))
        && (type == UIA_EditControlTypeId || type == UIA_ComboBoxControlTypeId || type == UIA_DocumentControlTypeId);
}

} // namespace

QRect textCursor(HWND window) {
    GUITHREADINFO info{};
    info.cbSize = sizeof info;
    if (!GetGUIThreadInfo(GetWindowThreadProcessId(window, nullptr), &info) || !info.hwndCaret || isScaledByWindows(window))
        return {};
    POINT corner{info.rcCaret.left, info.rcCaret.top};
    if (info.rcCaret.bottom <= info.rcCaret.top || !ClientToScreen(info.hwndCaret, &corner))
        return {};
    // Some apps make it zero pixels wide, because they draw their own.
    const QSize size(info.rcCaret.right - info.rcCaret.left, info.rcCaret.bottom - info.rcCaret.top);
    return partInside(window, QRect(QPoint(corner.x, corner.y), size.expandedTo({1, 1})));
}

Automation::Automation() {
    ComPtr<IUIAutomation2> automation;
    if (FAILED(CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation))))
        return;
    automation->put_ConnectionTimeout(AnswerLimitMs);
    automation->put_TransactionTimeout(AnswerLimitMs);
    m_automation = automation;
}

Automation::~Automation() = default;

QRect Automation::inputField(HWND window) const {
    ComPtr<IUIAutomationElement> focused;
    if (!m_automation || FAILED(m_automation->GetFocusedElement(&focused)) || !focused)
        return {};
    const QRect cursor = partInside(window, cursorArea(focused.Get()));
    if (!cursor.isEmpty())
        return cursor;
    RECT field{};
    if (!takesText(focused.Get()) || FAILED(focused->get_CurrentBoundingRectangle(&field)))
        return {};
    return partInside(window, fromWindows(field));
}

Finder::Finder(QObject *parent) : QObject(parent), m_thread([this] { run(); }) {}

Finder::~Finder() {
    {
        const std::lock_guard lock(m_mutex);
        m_stopping = true;
    }
    m_wake.notify_one();
    m_thread.join();
}

int Finder::look(HWND window) {
    int number = 0;
    {
        const std::lock_guard lock(m_mutex);
        number = ++m_searches;
        m_next = Search{number, window};
    }
    m_wake.notify_one();
    return number;
}

void Finder::run() {
    const bool ready = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    // Made at the first search, so it costs nothing for who never pastes.
    std::optional<Automation> automation;
    std::unique_lock lock(m_mutex);
    while (true) {
        m_wake.wait(lock, [this] { return m_stopping || m_next; });
        if (m_stopping)
            break;
        const Search search = *std::exchange(m_next, std::nullopt);
        lock.unlock();
        QRect area = textCursor(search.window);
        if (area.isEmpty()) {
            if (!automation)
                automation.emplace();
            area = automation->inputField(search.window);
        }
        QMetaObject::invokeMethod(this, [this, search, area] { emit found(search.number, area); }, Qt::QueuedConnection);
        lock.lock();
    }
    lock.unlock();
    automation.reset(); // Before COM goes away.
    if (ready)
        CoUninitialize();
}

} // namespace WindowsField
