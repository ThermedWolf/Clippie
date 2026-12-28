#pragma once

#include <QObject>
#include <QRect>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <qt_windows.h>
#include <thread>
#include <wrl/client.h>

struct IUIAutomation;

// Finds where the user types: the text cursor, or else the input field around it.
// Only the place is ever asked for, never the text. Places are in real pixels, and
// empty when the app does not tell.
namespace WindowsField {

// The text cursor of apps that use the one Windows offers. Answers at once.
QRect textCursor(HWND window);

// Asks through UI Automation, which most other apps support. The app itself has to
// answer, so this can take a while. Needs COM on the thread that uses it.
class Automation {
public:
    Automation();
    ~Automation();
    QRect inputField(HWND window) const;

private:
    Microsoft::WRL::ComPtr<IUIAutomation> m_automation;
};

// Looks on a thread of its own, so an app that hangs does not hold up Clippie.
class Finder : public QObject {
    Q_OBJECT

public:
    explicit Finder(QObject *parent = nullptr);
    ~Finder() override;
    // Answers with found() and the returned number. A newer search replaces one
    // that has not started.
    int look(HWND window);

signals:
    void found(int search, const QRect &area);

private:
    struct Search {
        int number = 0;
        HWND window = nullptr;
    };
    void run();

    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::optional<Search> m_next;
    bool m_stopping = false;
    int m_searches = 0;
    std::thread m_thread; // Last, since it uses the others.
};

} // namespace WindowsField
