#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QMimeData>
#include <QProcess>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <atomic>
#include <functional>
#include <qt_windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <thread>

#include "autostart.h"
#include "clip_image.h"
#include "clipboard_monitor.h"
#include "history_key.h"
#include "history_store.h"
#include "pictures.h"
#include "theme.h"
#include "windows_clipboard.h"
#include "windows_field.h"
#include "windows_shortcuts.h"

// Runs the real Clippie beside a small editor in a process of its own, and
// presses real keys. Before every key it checks that one of those two has the
// keyboard, so nothing ends up in the user's own windows.

namespace {

constexpr auto TargetClass = L"ClippieTestTarget";
constexpr int EditorTop = 200;

LRESULT CALLBACK targetProcedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    const HWND editor = GetWindow(window, GW_CHILD);
    if (message == WM_SIZE && editor)
        MoveWindow(editor, 0, 0, LOWORD(l), HIWORD(l), TRUE);
    else if (message == WM_SETFOCUS && editor)
        SetFocus(editor);
    else if (message == WM_DESTROY)
        PostQuitMessage(0);
    return DefWindowProcW(window, message, w, l);
}

// The size and a sum of the pixels, so the editor can show which image it got.
QString signOf(const QSize &size, const std::function<quint32(int x, int y)> &colorAt) {
    quint32 sum = 0;
    for (int y = 0; y < size.height(); ++y)
        for (int x = 0; x < size.width(); ++x)
            sum = sum * 31 + (colorAt(x, y) & 0xffffff);
    return QStringLiteral("%1x%2 %3").arg(size.width()).arg(size.height()).arg(sum);
}

// Reads the pixels as an ordinary program does, without Qt.
QString pastedImage(HWND window) {
    if (!OpenClipboard(window))
        return QStringLiteral("busy");
    QString sign = QStringLiteral("no image");
    if (const HANDLE data = GetClipboardData(CF_DIB)) {
        const auto *header = static_cast<const BITMAPINFOHEADER *>(GlobalLock(data));
        const int bytes = header->biBitCount / 8;
        const DWORD masks = header->biSize == sizeof(BITMAPINFOHEADER) && header->biCompression == BI_BITFIELDS ? 12 : 0;
        const auto *pixels = reinterpret_cast<const BYTE *>(header) + header->biSize + masks;
        const qsizetype row = (qsizetype(header->biWidth) * header->biBitCount + 31) / 32 * 4;
        const int height = std::abs(int(header->biHeight));
        if (bytes == 3 || bytes == 4)
            sign = signOf({int(header->biWidth), height}, [&](int x, int y) {
                const BYTE *pixel = pixels + (header->biHeight > 0 ? height - 1 - y : y) * row + x * bytes;
                return quint32(pixel[2] << 16 | pixel[1] << 8 | pixel[0]);
            });
        GlobalUnlock(data);
    }
    CloseClipboard();
    return sign;
}

int runTarget() {
    WNDCLASSW type{};
    type.lpfnWndProc = targetProcedure;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = TargetClass;
    RegisterClassW(&type);
    const HWND window = CreateWindowW(TargetClass, L"Clippie test target", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 100,
                                      EditorTop, 700, 300, nullptr, nullptr, type.hInstance, nullptr);
    CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL, 0, 0, 680, 260, window, nullptr,
                  type.hInstance, nullptr);
    ShowWindow(window, SW_SHOWNORMAL);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        // An editor for text alone would ignore an image.
        constexpr WPARAM CtrlV = 0x16;
        if (message.message == WM_CHAR && message.wParam == CtrlV && !IsClipboardFormatAvailable(CF_UNICODETEXT)) {
            SetWindowTextW(message.hwnd, qUtf16Printable(pastedImage(window)));
            continue;
        }
        DispatchMessageW(&message);
    }
    return 0;
}

DWORD processOf(HWND window) {
    DWORD id = 0;
    GetWindowThreadProcessId(window, &id);
    return id;
}

INPUT keyInput(int key, bool down, WORD scanCode = 0) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = WORD(key);
    input.ki.wScan = scanCode ? scanCode : WORD(MapVirtualKeyW(UINT(key), MAPVK_VK_TO_VSC));
    input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    return input;
}

} // namespace

class WindowsTests : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_profile;
    QProcess m_target;
    QProcess m_clippie;
    HWND m_window = nullptr;
    HWND m_editor = nullptr;
    HWND m_bar = nullptr;

    static QString clippiePath() { return QCoreApplication::applicationDirPath() + "/clippie.exe"; }

    static HWND windowOf(const QProcess &process, const wchar_t *title) {
        HWND found = nullptr;
        while ((found = FindWindowExW(nullptr, found, nullptr, title)))
            if (processOf(found) == DWORD(process.processId()) && IsWindowVisible(found))
                return found;
        return nullptr;
    }

    bool targetIsActive() const { return GetForegroundWindow() == m_window; }
    bool clippieIsActive() const { return processOf(GetForegroundWindow()) == DWORD(m_clippie.processId()); }

    void send(QList<INPUT> inputs) {
        QVERIFY2(targetIsActive() || clippieIsActive(), "another window has the keyboard");
        for (INPUT &input : inputs) {
            SendInput(1, &input, sizeof input);
            QTest::qWait(15);
        }
    }
    void key(int virtualKey, bool down) { send({keyInput(virtualKey, down)}); }
    void tap(int virtualKey) { send({keyInput(virtualKey, true), keyInput(virtualKey, false)}); }
    void chord(int virtualKey) {
        send({keyInput(VK_LCONTROL, true), keyInput(VK_LMENU, true), keyInput(virtualKey, true),
              keyInput(virtualKey, false), keyInput(VK_LMENU, false), keyInput(VK_LCONTROL, false)});
    }

    static void moveMouse(int x, int y) {
        SetCursorPos(x, y);
        INPUT nudge{}; // SetCursorPos alone does not reach every window.
        nudge.type = INPUT_MOUSE;
        nudge.mi.dx = 1;
        nudge.mi.dwFlags = MOUSEEVENTF_MOVE;
        SendInput(1, &nudge, sizeof nudge);
        QTest::qWait(20);
    }
    static void mouseButton(bool down) {
        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
        SendInput(1, &input, sizeof input);
        QTest::qWait(30);
    }

    QString editorText() const {
        wchar_t text[2048]{};
        SendMessageW(m_editor, WM_GETTEXT, std::size(text), LPARAM(text));
        return QString::fromWCharArray(text);
    }
    void setEditorText(const wchar_t *text) const { SendMessageW(m_editor, WM_SETTEXT, 0, LPARAM(text)); }

    void focusTarget() {
        INPUT nothing{}; // Lets this process choose the active window.
        nothing.type = INPUT_MOUSE;
        SendInput(1, &nothing, sizeof nothing);
        SetForegroundWindow(m_window);
        QTRY_VERIFY(targetIsActive());
    }

    static void copy(const QString &text) {
        QGuiApplication::clipboard()->setText(text);
        QTest::qWait(400); // Clippie hears about it on its own time, and a busy machine takes long.
    }

    // As a password manager does it, without Qt in between.
    void copyPassword(const std::wstring &words) {
        QVERIFY(QTest::qWaitFor([this] { return bool(OpenClipboard(m_editor)); }));
        EmptyClipboard();
        const HGLOBAL text = GlobalAlloc(GMEM_MOVEABLE, (words.size() + 1) * sizeof(wchar_t));
        memcpy(GlobalLock(text), words.c_str(), (words.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(text);
        SetClipboardData(CF_UNICODETEXT, text);
        SetClipboardData(RegisterClipboardFormatW(L"CanIncludeInClipboardHistory"),
                         GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DWORD)));
        CloseClipboard();
    }

    // As a program without Qt does it.
    void copyBytes(const QList<std::pair<UINT, QByteArray>> &formats) {
        QVERIFY(QTest::qWaitFor([this] { return bool(OpenClipboard(m_editor)); }));
        EmptyClipboard();
        for (const auto &[format, data] : formats) {
            const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, SIZE_T(data.size()));
            memcpy(GlobalLock(memory), data.constData(), size_t(data.size()));
            GlobalUnlock(memory);
            SetClipboardData(format, memory);
        }
        CloseClipboard();
    }
    void copyBytes(UINT format, const QByteArray &data) { copyBytes({{format, data}}); }

    static UINT dropEffect() { return RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT); }
    static QByteArray bytesOf(DWORD number) { return QByteArray(reinterpret_cast<const char *>(&number), sizeof number); }
    // What File Explorer puts on the clipboard.
    static QByteArray droppedFiles(const QStringList &paths) {
        DROPFILES header{};
        header.pFiles = sizeof header;
        header.fWide = TRUE;
        const QString names = paths.join(QChar(0)) + QChar(0) + QChar(0);
        return QByteArray(reinterpret_cast<const char *>(&header), sizeof header)
            + QByteArray(reinterpret_cast<const char *>(names.utf16()), names.size() * qsizetype(sizeof(QChar)));
    }

    // As File Explorer reads them when the user pastes there.
    QStringList filesOnClipboard(DWORD &effect) {
        if (!QTest::qWaitFor([this] { return bool(OpenClipboard(m_editor)); }))
            return {};
        QStringList paths;
        if (const auto dropped = static_cast<HDROP>(GetClipboardData(CF_HDROP)))
            for (UINT i = 0; i < DragQueryFileW(dropped, 0xffffffff, nullptr, 0); ++i) {
                wchar_t path[MAX_PATH]{};
                DragQueryFileW(dropped, i, path, MAX_PATH);
                paths << QString::fromWCharArray(path);
            }
        if (const HANDLE data = GetClipboardData(dropEffect())) {
            effect = *static_cast<const DWORD *>(GlobalLock(data));
            GlobalUnlock(data);
        }
        CloseClipboard();
        return paths;
    }

    QList<ClipSummary> savedFiles() const {
        HistoryStore history;
        if (!history.open(m_profile.filePath("history.db"), [this](bool) { return historyKey(m_profile.path(), false); }))
            return {};
        QList<ClipSummary> files = history.recent();
        files.removeIf([](const ClipSummary &clip) { return !clip.isFiles(); });
        return files;
    }

    // What Print Screen gives: four bytes for each pixel, of which the last means nothing.
    static QByteArray screenshotOf(const QImage &picture) {
        BITMAPINFOHEADER header{};
        header.biSize = sizeof header;
        header.biWidth = picture.width();
        header.biHeight = picture.height();
        header.biPlanes = 1;
        header.biBitCount = 32;
        QByteArray dib(reinterpret_cast<const char *>(&header), sizeof header);
        for (int y = picture.height() - 1; y >= 0; --y)
            for (int x = 0; x < picture.width(); ++x) {
                const quint32 color = picture.pixel(x, y) & 0xffffff;
                dib.append(reinterpret_cast<const char *>(&color), sizeof color);
            }
        return dib;
    }

    QList<QImage> savedImages() const {
        HistoryStore history;
        if (!history.open(m_profile.filePath("history.db"), [this](bool) { return historyKey(m_profile.path(), false); }))
            return {};
        QList<QImage> images;
        for (const ClipSummary &clip : history.recent())
            if (clip.isImage())
                images << QImage::fromData(history.image(clip.id), "png").convertToFormat(QImage::Format_ARGB32);
        return images;
    }

    // Only one program at a time can read the clipboard.
    void keepClipboardBusy() {
        QVERIFY(QTest::qWaitFor([this] { return bool(OpenClipboard(m_editor)); }));
        QTest::qWait(250);
        CloseClipboard();
        QTest::qWait(400);
    }

    int barHeight() const {
        RECT area{};
        GetWindowRgnBox(m_bar, &area);
        return int(area.bottom - area.top);
    }

private slots:
    void initTestCase() {
        QVERIFY2(!FindWindowW(nullptr, L"Clippie"), "quit the running Clippie first");
        m_target.start(QCoreApplication::applicationFilePath(), {"--target"});
        QTRY_VERIFY((m_window = windowOf(m_target, L"Clippie test target")));
        m_editor = FindWindowExW(m_window, nullptr, L"EDIT", nullptr);
        QVERIFY(m_editor);

        QSettings(m_profile.filePath("settings.ini"), QSettings::IniFormat).setValue("discoverable", false);
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert("CLIPPIE_PROFILE_DIR", m_profile.path());
        m_clippie.setProcessEnvironment(environment);
        m_clippie.setProcessChannelMode(QProcess::ForwardedChannels);
        m_clippie.start(clippiePath(), QStringList());
        QTRY_VERIFY_WITH_TIMEOUT((m_bar = windowOf(m_clippie, L"Clippie")), 20000);
        QTest::qWait(500);
    }

    void init() {
        moveMouse(300, EditorTop + 250);
        focusTarget();
        setEditorText(L"");
    }

    // A failed check leaves the keys down, which would fail the next tests too.
    void cleanup() {
        for (const int virtualKey : {VK_LMENU, VK_LCONTROL}) {
            if (!(GetAsyncKeyState(virtualKey) & 0x8000))
                continue;
            INPUT release = keyInput(virtualKey, false);
            SendInput(1, &release, sizeof release);
        }
    }

    void cleanupTestCase() {
        for (QProcess *process : {&m_clippie, &m_target}) {
            process->kill();
            process->waitForFinished();
        }
    }

    void typesARecentCopy() {
        copy("second é😀");
        copy("first");
        chord('1');
        QTRY_COMPARE(editorText(), QStringLiteral("first"));
        chord('2');
        QTRY_COMPARE(editorText(), QStringLiteral("firstsecond é😀"));
    }

    void pastesWhileTheKeysAreHeld() {
        copy("second");
        copy("first");
        key(VK_LCONTROL, true);
        key(VK_LMENU, true);
        tap('1');
        QTRY_COMPARE(editorText(), QStringLiteral("first"));
        tap('2'); // The app was told the keys are up, but they still count for Clippie.
        QTRY_COMPARE(editorText(), QStringLiteral("firstsecond"));
        key(VK_LMENU, false);
        key(VK_LCONTROL, false);
        QTest::qWait(200);
        QCOMPARE(editorText(), QStringLiteral("firstsecond"));
        QVERIFY(targetIsActive()); // No menu opened.
    }

    void holdingTheKeysShowsThePopUp() {
        copy("held");
        const auto popUp = [this] { return windowOf(m_clippie, L"Clippie keys"); };
        QTRY_VERIFY(!popUp());
        key(VK_LCONTROL, true);
        key(VK_LMENU, true);
        QTest::qWait(100);
        QVERIFY(!popUp());
        QTRY_VERIFY(popUp());
        QVERIFY(targetIsActive());
        key(VK_LMENU, false);
        key(VK_LCONTROL, false);
        QTRY_VERIFY(!popUp());

        // A digit pastes at once, and closes it.
        key(VK_LCONTROL, true);
        key(VK_LMENU, true);
        QTRY_VERIFY(popUp());
        tap('1');
        QTRY_COMPARE(editorText(), QStringLiteral("held"));
        QTRY_VERIFY(!popUp());
        key(VK_LMENU, false);
        key(VK_LCONTROL, false);
        setEditorText(L"");

        // Another key: the user knows what to press.
        key(VK_LCONTROL, true);
        key(VK_LMENU, true);
        tap(VK_F24);
        QTest::qWait(800);
        QVERIFY(!popUp());
        key(VK_LMENU, false);
        key(VK_LCONTROL, false);

        // The user is about to drag.
        key(VK_LCONTROL, true);
        key(VK_LMENU, true);
        QTest::qWait(150); // Clippie has to see where the pointer was.
        moveMouse(340, EditorTop + 250);
        QTest::qWait(800);
        QVERIFY(!popUp());
        key(VK_LMENU, false);
        key(VK_LCONTROL, false);
        QVERIFY(targetIsActive());
        QCOMPARE(editorText(), QString());
    }

    void findsWhereTheUserTypes() {
        const auto areaOf = [](HWND window) {
            RECT area{};
            GetWindowRect(window, &area);
            return QRect(area.left, area.top, area.right - area.left, area.bottom - area.top);
        };
        const QRect editor = areaOf(m_editor);
        const QRect atStart = WindowsField::textCursor(m_window);
        QVERIFY(!atStart.isEmpty() && editor.contains(atStart));
        setEditorText(L"sample words here");
        SendMessageW(m_editor, EM_SETSEL, 17, 17);
        QTRY_VERIFY(WindowsField::textCursor(m_window).left() > atStart.left() + 50);
        const QRect atEnd = WindowsField::textCursor(m_window);
        QVERIFY(editor.contains(atEnd));

        // The way for apps without a text cursor of Windows.
        const WindowsField::Automation automation;
        QRect asked;
        QTRY_VERIFY(!(asked = automation.inputField(m_window)).isEmpty()); // It may be slow at first.
        QVERIFY(editor.contains(asked));

        WindowsField::Finder finder;
        QSignalSpy found(&finder, &WindowsField::Finder::found);
        const int search = finder.look(m_window);
        QTRY_COMPARE(found.count(), 1);
        QCOMPARE(found.at(0).at(0).toInt(), search);
        QCOMPARE(found.at(0).at(1).toRect(), atEnd);
        finder.look(nullptr); // A window that is gone.
        QTRY_COMPARE(found.count(), 2);
    }

    void pastesSeveralLinesAtOnce() {
        copy("line a\nline b");
        chord('1');
        QTRY_COMPARE(editorText(), QStringLiteral("line a\r\nline b"));
    }

    // AltGr also arrives as Ctrl+Alt; on US-International AltGr+5 is a €.
    void altGrStaysWithTheApp() {
        copy("not wanted");
        send({keyInput(VK_LCONTROL, true, 0x21D), keyInput(VK_RMENU, true), keyInput('1', true), keyInput('1', false),
              keyInput(VK_RMENU, false), keyInput(VK_LCONTROL, false, 0x21D)});
        QTest::qWait(400);
        QVERIFY(!editorText().contains("not wanted"));
    }

    void historyTakesTheKeyboardAndGivesItBack() {
        copy("older");
        copy("newer");
        chord('V');
        QTRY_VERIFY(clippieIsActive());
        QTest::qWait(300);
        tap(VK_RIGHT);
        tap(VK_RETURN);
        QTRY_VERIFY(targetIsActive());
        QTRY_COMPARE(editorText(), QStringLiteral("older"));

        chord('V');
        QTRY_VERIFY(clippieIsActive());
        tap(VK_ESCAPE);
        QTRY_VERIFY(targetIsActive());
    }

    void theHistoryClosesWithItsAnimation() {
        chord('V');
        QTRY_VERIFY(clippieIsActive());
        QTest::qWait(500);
        QVERIFY(barHeight() > 30);
        QElapsedTimer closing;
        closing.start();
        tap(VK_ESCAPE);
        // What the mask leaves out is not drawn, so it may only shrink after the 220 ms of the panel.
        while (barHeight() > 30 && closing.elapsed() < 5000)
            QTest::qWait(5);
        const qint64 took = closing.elapsed();
        QVERIFY2(took >= 220 && took < 5000, qPrintable(QStringLiteral("took %1 ms").arg(took)));
    }

    void clickingElsewhereClosesTheHistory() {
        chord('V');
        QTRY_VERIFY(clippieIsActive());
        QTest::qWait(300);
        mouseButton(true); // Over the editor, where init() left the pointer.
        mouseButton(false);
        QTRY_VERIFY(targetIsActive());
        QTRY_VERIFY(barHeight() < 30);
    }

    void switchingAwayClosesTheHistory() {
        chord('V');
        QTRY_VERIFY(clippieIsActive());
        QTRY_VERIFY(barHeight() > 30);
        focusTarget();
        QTRY_VERIFY(barHeight() < 30);
        QVERIFY(targetIsActive());
    }

    void draggingCopiesTheSelection() {
        copy("before");
        setEditorText(L"sample words here");
        RECT area{};
        GetWindowRect(m_editor, &area);
        moveMouse(area.left + 1, area.top + 8); // From the middle of a letter on, it is not selected.
        key(VK_LCONTROL, true);
        key(VK_LMENU, true);
        mouseButton(true);
        for (int x = 0; x <= 400; x += 40)
            moveMouse(area.left + 1 + x, area.top + 8);
        mouseButton(false);
        key(VK_LMENU, false);
        key(VK_LCONTROL, false);
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("sample words here"));
        QCOMPARE(editorText(), QStringLiteral("sample words here"));
        QVERIFY(targetIsActive()); // The Alt key did not open a menu.

        QTest::qWait(700); // Until the flight into the bar is over.
        SendMessageW(m_editor, EM_SETSEL, WPARAM(-1), 0);
        setEditorText(L"");
        chord('2');
        QTRY_COMPARE(editorText(), QStringLiteral("before"));
    }

    void aQuickDragStartsWhereThePressWas() {
        copy("before");
        setEditorText(L"sample words here");
        RECT area{};
        GetWindowRect(m_editor, &area);
        moveMouse(area.left + 1, area.top + 8);
        key(VK_LCONTROL, true);
        key(VK_LMENU, true);
        INPUT inputs[3]{}; // All at once, so the pointer has moved on before Clippie can act.
        for (INPUT &input : inputs)
            input.type = INPUT_MOUSE;
        inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        inputs[1].mi.dwFlags = MOUSEEVENTF_MOVE;
        inputs[1].mi.dx = 300;
        inputs[2].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(3, inputs, sizeof(INPUT));
        QTest::qWait(30);
        key(VK_LMENU, false);
        key(VK_LCONTROL, false);
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("sample words here"));
        QVERIFY(!(GetAsyncKeyState(VK_LBUTTON) & 0x8000)); // Nothing is left pressed.
        QVERIFY(targetIsActive());
        QTest::qWait(700); // Until the flight into the bar is over.
    }

    void aClickWithTheKeysHeldCopiesNothing() {
        copy("kept");
        setEditorText(L"some text");
        SendMessageW(m_editor, EM_SETSEL, 0, -1);
        key(VK_LCONTROL, true);
        key(VK_LMENU, true);
        mouseButton(true);
        mouseButton(false);
        key(VK_LMENU, false);
        key(VK_LCONTROL, false);
        QTest::qWait(500);
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("kept"));
    }

    // With the setting on, only a drag that starts over text sends the copy keys.
    void everyDragOverTextCopiesWhenChosen() {
        copy("before");
        setEditorText(L"sample words here");
        ClipboardMonitor monitor;
        WindowsShortcuts shortcuts; // Beside the running Clippie, where the setting is off.
        connect(&shortcuts, &Shortcuts::dragStarted, &monitor, &ClipboardMonitor::beginSelection);
        connect(&shortcuts, &Shortcuts::dragFinished, &monitor, &ClipboardMonitor::finishSelection);
        QSignalSpy finished(&shortcuts, &Shortcuts::dragFinished);
        QSignalSpy moved(&shortcuts, &Shortcuts::dragMoved), ended(&shortcuts, &Shortcuts::dragEnded);
        shortcuts.setKeys({"CTRL", "ALT", "SHIFT"}, "B", "Down");
        RECT area{};
        GetWindowRect(m_editor, &area);
        const auto drag = [](int x, int y, int distance) {
            moveMouse(x, y);
            mouseButton(true);
            for (int step = 1; step <= 5; ++step)
                moveMouse(x + distance * step / 5, y);
            mouseButton(false);
            QTest::qWait(300);
        };
        drag(area.left + 1, area.top + 8, 400);
        QCOMPARE(finished.count(), 0);
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("before"));

        shortcuts.setCopiesEveryDrag(true);
        QTest::qWait(100);
        drag(area.left + 1, area.top + 8, 400);
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("sample words here"));
        QCOMPARE(finished.count(), 1);
        QCOMPARE(moved.count(), 1);
        QVERIFY(ended.count() >= 1);

        copy("kept");
        SendMessageW(m_editor, EM_SETSEL, WPARAM(-1), 0);
        moveMouse(area.left + 1, area.top + 8);
        mouseButton(true);
        moveMouse(area.left + 401, area.top + 8);
        mouseButton(false);
        key(VK_LCONTROL, true); // On the way to Ctrl+X: Clippie must keep out of it.
        QTest::qWait(400);
        key(VK_LCONTROL, false);
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("kept"));
        QCOMPARE(editorText(), QStringLiteral("sample words here"));
        QCOMPARE(finished.count(), 2); // It did see the drag.
        finished.clear();
        drag(area.left + 1, area.top + 8, 400);
        QTRY_COMPARE(finished.count(), 1);

        moved.clear();
        drag(area.left + 100, area.top + 8, 0); // A click.
        drag(area.left + 200, area.top - 15, 60); // The title bar: this moves the window.
        QCOMPARE(finished.count(), 1);
        QCOMPARE(moved.count(), 0);
        shortcuts.setCopiesEveryDrag(false);
        QTest::qWait(100);
        GetWindowRect(m_editor, &area);
        drag(area.left + 1, area.top + 8, 400);
        QCOMPARE(finished.count(), 1);
        SetWindowPos(m_window, nullptr, 100, EditorTop, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        QVERIFY(targetIsActive());
    }

    // Windows calls the hooks again when the mouse moves while they send keys.
    void theShortcutsSurviveAMovingMouse() {
        copy("still works");
        std::atomic_bool done = false;
        std::thread hand([&done] {
            for (int step = 1; !done; step = -step) {
                INPUT move{};
                move.type = INPUT_MOUSE;
                move.mi.dx = step;
                move.mi.dwFlags = MOUSEEVENTF_MOVE;
                SendInput(1, &move, sizeof move);
            }
        });
        for (int i = 0; i < 10 && targetIsActive(); ++i) {
            key(VK_LCONTROL, true);
            key(VK_LMENU, true);
            mouseButton(true);
            mouseButton(false);
            key(VK_LMENU, false);
            key(VK_LCONTROL, false);
        }
        done = true;
        hand.join();
        setEditorText(L"");
        chord('1');
        QTRY_COMPARE(editorText(), QStringLiteral("still works"));
    }

    void privateCopiesArePastedButNotSaved() {
        copy("public");
        copyPassword(L"hunter2");
        QTest::qWait(300);
        copyPassword(L"hunter3");
        keepClipboardBusy();
        ClipboardMonitor receiver(nullptr, 500); // Places a password as sync does.
        receiver.setPrivateText("hunter4");
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("hunter4"));
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), QString());
        copyPassword(L"hunter5");
        QTest::qWait(400);
        chord('1');
        QTRY_COMPARE(editorText(), QStringLiteral("hunter5"));
        QFile saved(m_profile.filePath("history.db"));
        QVERIFY(saved.open(QIODevice::ReadOnly));
        const QByteArray content = saved.readAll();
        QVERIFY(!content.contains("public") && !content.contains("hunter")); // Encrypted.
        HistoryStore history;
        QVERIFY(history.open(saved.fileName(), [this](bool) { return historyKey(m_profile.path(), false); }));
        QVERIFY(history.isEncrypted());
        QStringList copies;
        for (const ClipSummary &clip : history.recent())
            copies.append(clip.preview);
        QVERIFY(copies.contains("public"));
        QVERIFY(copies.filter("hunter").isEmpty());
        copy("public"); // In front again, for the tests that follow.
    }

    void imagesAreSavedAndPasted() {
        const QImage picture = QImage::fromData(Pictures::noise(31, 20, 1)).convertToFormat(QImage::Format_RGB32);
        const auto sign = signOf(picture.size(), [&](int x, int y) { return picture.pixel(x, y); });
        const UINT png = RegisterClipboardFormatW(L"PNG");
        copyBytes(CF_DIB, screenshotOf(picture));
        QTRY_COMPARE(savedImages().size(), 1);
        QCOMPARE(savedImages().constFirst(), picture.convertToFormat(QImage::Format_ARGB32)); // Not see-through.
        QTest::qWait(200);
        chord('1');
        QTRY_COMPARE(editorText(), sign);
        QTest::qWait(400);
        QCOMPARE(savedImages().size(), 1); // Its own paste is no new copy.

        QImage glass = picture.convertToFormat(QImage::Format_ARGB32);
        glass.setPixel(0, 0, qRgba(10, 20, 30, 128));
        copyBytes(png, Pictures::fileOf(glass));
        QTRY_COMPARE(savedImages().size(), 2);
        QCOMPARE(savedImages().constFirst(), glass);
    }

    void unusableImagesAreNotSaved() {
        const qsizetype before = savedImages().size();
        QByteArray gigabytes = screenshotOf(QImage(10, 10, QImage::Format_RGB32));
        reinterpret_cast<BITMAPINFOHEADER *>(gigabytes.data())->biWidth = 60000;
        reinterpret_cast<BITMAPINFOHEADER *>(gigabytes.data())->biHeight = 60000;
        const QByteArray tooMany = Pictures::fileOf(QImage(10000, 5001, QImage::Format_Mono), "bmp").sliced(14);
        for (const QByteArray &dib : {gigabytes, tooMany}) {
            copyBytes(CF_DIB, dib);
            QTest::qWait(400);
        }
        const UINT png = RegisterClipboardFormatW(L"PNG");
        // Another format under the name of PNG, and one with more bytes than allowed.
        for (const QByteArray &data : {Pictures::fileOf(QImage(10, 10, QImage::Format_RGB32), "bmp"),
                                       Pictures::plain(10, 10) + QByteArray(ClipImage::MaxBytes, 'x')}) {
            copyBytes(png, data);
            QTest::qWait(400);
        }
        QCOMPARE(savedImages().size(), before);
        copy("after the images"); // Clippie still works.
        chord('1');
        QTRY_COMPARE(editorText(), QStringLiteral("after the images"));
    }

    void damagedListsOfFilesAreRefused() {
        const QByteArray good = droppedFiles({"C:\\a", "C:\\b c"});
        QCOMPARE(WindowsClipboard::pathsIn(good), QStringList({"C:/a", "C:/b c"}));
        const auto withStart = [&](DWORD start) { return bytesOf(start) + good.sliced(sizeof(DWORD)); };
        for (const DWORD start : {DWORD(0), DWORD(good.size() + 1), DWORD(0xffffffff)})
            QCOMPARE(WindowsClipboard::pathsIn(withStart(start)), QStringList());
        QCOMPARE(WindowsClipboard::pathsIn(withStart(DWORD(good.size()))), QStringList());
        QCOMPARE(WindowsClipboard::pathsIn(good.first(10)), QStringList());
        QCOMPARE(WindowsClipboard::pathsIn({}), QStringList());
        // Cut off in the last name.
        QCOMPARE(WindowsClipboard::pathsIn(good.chopped(6)), QStringList("C:/a"));
    }

    void filesAreSavedAndPasted() {
        QTemporaryDir folder;
        QFile file(folder.filePath("a file.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("12345") == 5);
        file.close();
        const QString path = QDir::toNativeSeparators(file.fileName());

        copyBytes({{CF_HDROP, droppedFiles({path})}, {dropEffect(), bytesOf(DROPEFFECT_COPY | DROPEFFECT_LINK)}});
        QTRY_COMPARE(savedFiles().size(), 1);
        QCOMPARE(savedFiles().constFirst().preview, QStringLiteral("a file.txt"));
        QCOMPARE(savedFiles().constFirst().fileSize, 5);
        copy("something else");
        setEditorText(L"");
        focusTarget();
        chord('2');
        QTRY_COMPARE(editorText(), path); // An editor for text gets where it is.
        DWORD effect = 0;
        QCOMPARE(filesOnClipboard(effect), QStringList(path));
        QCOMPARE(effect, DWORD(DROPEFFECT_COPY));
        QTest::qWait(400);
        QCOMPARE(savedFiles().size(), 1); // Its own paste is no new copy.

        // Cut files are about to move, and a device is no file.
        copyBytes({{CF_HDROP, droppedFiles({path + "2"})}, {dropEffect(), bytesOf(DROPEFFECT_MOVE)}});
        QTest::qWait(400);
        copyBytes(CF_HDROP, droppedFiles({"\\\\.\\PhysicalDrive0"}));
        QTest::qWait(400);
        QCOMPARE(savedFiles().size(), 1);
        // Kept, but no server is asked about it: that would send it the user's login.
        copyBytes(CF_HDROP, droppedFiles({"\\\\192.0.2.1\\share\\file.txt"}));
        QTRY_COMPARE(savedFiles().size(), 2);
        QCOMPARE(savedFiles().constFirst().fileSize, ClipFiles::UnknownSize);

        copy("before the last"); // The file is the fourth now.
        QVERIFY(file.remove());
        setEditorText(L"");
        focusTarget();
        chord('4');
        QTest::qWait(800);
        QCOMPARE(editorText(), QString());
        copy("after the files");
        chord('1');
        QTRY_COMPARE(editorText(), QStringLiteral("after the files"));
    }

    void hoveringOpensTheBar() {
        QTRY_VERIFY(barHeight() > 0 && barHeight() < 30);
        RECT area{};
        GetWindowRect(m_bar, &area);
        moveMouse((area.left + area.right) / 2, area.top + 2);
        QTRY_VERIFY(barHeight() > 30);
        QVERIFY(targetIsActive());
        moveMouse(300, EditorTop + 250);
        QTRY_VERIFY(barHeight() < 30);
    }

    void arrowKeysReachTheHoveredBarOnly() {
        copy("from the bar");
        setEditorText(L"");
        RECT area{};
        GetWindowRect(m_bar, &area);
        moveMouse((area.left + area.right) / 2, area.top + 2);
        QTRY_VERIFY(barHeight() > 30);
        tap('X'); // Typing goes on in the app.
        QTRY_COMPARE(editorText().toLower(), QStringLiteral("x"));
        QVERIFY(targetIsActive());
        tap(VK_RIGHT);
        QTRY_VERIFY(clippieIsActive());
        tap(VK_LEFT);
        tap(VK_DOWN);
        QTest::qWait(300);
        moveMouse(300, EditorTop + 250);
        QTest::qWait(500);
        QVERIFY(clippieIsActive()); // The history, which stays open.
        tap(VK_RETURN);
        QTRY_VERIFY(editorText().contains("from the bar"));
        QTRY_VERIFY(barHeight() < 30);
        SendMessageW(m_editor, EM_SETSEL, 0, 0);
        tap(VK_RIGHT); // The app has its arrow keys back.
        tap('Y');
        QTRY_COMPARE(editorText().at(1).toLower(), QChar('y'));
        QVERIFY(targetIsActive());
    }

    void anArrowKeyHeldBeforeHoveringStaysWithTheApp() {
        setEditorText(L"text");
        RECT area{};
        GetWindowRect(m_bar, &area);
        key(VK_RIGHT, true);
        moveMouse((area.left + area.right) / 2, area.top + 2);
        QTRY_VERIFY(barHeight() > 30);
        key(VK_RIGHT, true); // As the keyboard repeats it.
        key(VK_RIGHT, false);
        QTest::qWait(100);
        QVERIFY(targetIsActive());
        QVERIFY(!(GetAsyncKeyState(VK_RIGHT) & 0x8000));
        moveMouse(300, EditorTop + 250);
        QTRY_VERIFY(barHeight() < 30);
    }

    void theArrowKeysOpenTheSettings() {
        RECT area{};
        GetWindowRect(m_bar, &area);
        moveMouse((area.left + area.right) / 2, area.top + 2);
        QTRY_VERIFY(barHeight() > 30);
        for (int i = 0; i < 3; ++i)
            tap(VK_RIGHT);
        QTRY_VERIFY(clippieIsActive());
        tap(VK_DOWN);
        HWND settings = nullptr;
        QTRY_VERIFY((settings = windowOf(m_clippie, L"Clippie settings")));
        QTRY_COMPARE(GetForegroundWindow(), settings);
        moveMouse(300, EditorTop + 250);
        tap(VK_ESCAPE);
        QTRY_VERIFY(!windowOf(m_clippie, L"Clippie settings"));
        focusTarget();
    }

    void staysBehindFullscreenApps() {
        const auto onTop = [this] { return bool(GetWindowLongW(m_bar, GWL_EXSTYLE) & WS_EX_TOPMOST); };
        QVERIFY(onTop());
        const LONG style = GetWindowLongW(m_window, GWL_STYLE);
        SetWindowLongW(m_window, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN);
        SetWindowPos(m_window, HWND_TOP, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), SWP_FRAMECHANGED);
        QTRY_VERIFY(!onTop());
        SetWindowLongW(m_window, GWL_STYLE, style);
        SetWindowPos(m_window, HWND_TOP, 100, EditorTop, 700, 300, SWP_FRAMECHANGED);
        QTRY_VERIFY(onTop());
    }

    void reportsAShortcutOfAnotherProgram() {
        QVERIFY(RegisterHotKey(nullptr, 77, MOD_CONTROL | MOD_ALT | MOD_SHIFT, '3'));
        WindowsShortcuts shortcuts;
        shortcuts.setKeys({"CTRL", "ALT", "SHIFT"}, "V", "Down");
        QVERIFY2(shortcuts.problem().contains("Ctrl+Alt+Shift+3"), qPrintable(shortcuts.problem()));
        UnregisterHotKey(nullptr, 77);
        shortcuts.setKeys({"CTRL", "ALT", "SHIFT"}, "B", "Down");
        QCOMPARE(shortcuts.problem(), QString());
    }

    void sharesWithKeysOfItsOwn() {
        WindowsShortcuts shortcuts; // Beside the running Clippie, which has nobody to share with.
        QSignalSpy shared(&shortcuts, &Shortcuts::shareRequested), pasted(&shortcuts, &Shortcuts::pasteRequested);
        QSignalSpy held(&shortcuts, &Shortcuts::shareKeysHeld), released(&shortcuts, &Shortcuts::keysReleased);
        shortcuts.setShareKeys({"CTRL", "ALT", "SHIFT"});
        shortcuts.setKeys({"SUPER", "ALT", "SHIFT"}, "B", "Down");
        for (const int modifier : {VK_LCONTROL, VK_LMENU, VK_LSHIFT})
            key(modifier, true);
        QTRY_COMPARE(held.count(), 1);
        QTest::qWait(3 * Shortcuts::HoldPointerCheckMs);
        QCOMPARE(released.count(), 0);
        for (const int digit : {'2', '1'}) { // Without letting go in between.
            key(digit, true);
            key(digit, false);
        }
        for (const int modifier : {VK_LSHIFT, VK_LMENU, VK_LCONTROL})
            key(modifier, false);
        QTRY_COMPARE(released.count(), 1);
        QCOMPARE(held.count(), 1);
        QCOMPARE(shared.count(), 2);
        QCOMPARE(shared.at(0).at(0).toInt(), 1);
        QCOMPARE(shared.at(1).at(0).toInt(), 0);
        QCOMPARE(pasted.count(), 0);
        QCOMPARE(editorText(), QString());
    }

    void startsAtLoginThroughTheRunKey() {
        const QString key = "HKEY_CURRENT_USER\\Software\\ClippieTest";
        Autostart autostart(key, "C:/My Apps/clippie.exe");
        QVERIFY(autostart.available() && !autostart.enabled());
        autostart.setEnabled(true);
        QVERIFY(autostart.enabled() && !autostart.failed());
        QCOMPARE(QSettings(key + "\\Run", QSettings::NativeFormat).value("Clippie").toString(),
                 QStringLiteral("\"C:\\My Apps\\clippie.exe\""));
        {
            QSettings taskManager(key + "\\Explorer\\StartupApproved\\Run", QSettings::NativeFormat);
            taskManager.setValue("Clippie", QByteArray("\x03\0\0\0\0\0\0\0\0\0\0\0", 12));
        }
        QVERIFY(!autostart.enabled()); // Turned off in Task Manager.
        autostart.setEnabled(true);
        QVERIFY(autostart.enabled());
        autostart.setEnabled(false);
        QVERIFY(!autostart.enabled() && !autostart.failed());
        QSettings("HKEY_CURRENT_USER\\Software", QSettings::NativeFormat).remove("ClippieTest");
    }

    void followsTheWindowsColors() {
        const Theme theme;
        QVERIFY(theme.accent().isValid());
        QCOMPARE(theme.background(), theme.light() ? QColor("#F3F3F3") : QColor("#202020"));
    }

    // Last, because it ends the Clippie the other tests use.
    void opensSettingsAndQuits() {
        copy("after quitting");
        QCOMPARE(QProcess::execute(clippiePath(), {"--settings"}), 0);
        HWND settings = nullptr;
        QTRY_VERIFY((settings = windowOf(m_clippie, L"Clippie settings")));
        QTRY_VERIFY(GetForegroundWindow() == settings);
        PostMessageW(settings, WM_CLOSE, 0, 0);
        QTRY_VERIFY(!windowOf(m_clippie, L"Clippie settings"));
        QCOMPARE(m_clippie.state(), QProcess::Running);

        QCOMPARE(QProcess::execute(clippiePath(), {"--quit"}), 0);
        QTRY_COMPARE(m_clippie.state(), QProcess::NotRunning);
        QCOMPARE(m_clippie.exitStatus(), QProcess::NormalExit);
        QCOMPARE(m_clippie.exitCode(), 0);
    }
};

int main(int argc, char *argv[]) {
    if (argc > 1 && qstrcmp(argv[1], "--target") == 0)
        return runTarget();
    QGuiApplication app(argc, argv);
    WindowsTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "windows_tests.moc"
