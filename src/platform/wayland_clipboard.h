#pragma once

#include <QDeadlineTimer>
#include <QHash>
#include <QMutex>
#include <array>
#include <thread>

#include "clipboard_reader.h"

struct ext_data_control_device_v1;
struct ext_data_control_offer_v1;
struct wl_display;

// The clipboard on Wayland, over a connection and a thread of its own: an app may take
// seconds to hand over a copy, or never stop sending.
class WaylandClipboard : public ClipboardReader {
    Q_OBJECT

public:
    // Null when the desktop has no such clipboard access.
    static std::unique_ptr<WaylandClipboard> connect();
    ~WaylandClipboard() override;

    void read(QClipboard::Mode mode, const CopyReader::Wants &wants) override;

private:
    struct Offer {
        ext_data_control_offer_v1 *handle = nullptr;
        QStringList formats;
        // Tells one offer from the next, also when it gets the same address.
        quint64 number = 0;
    };
    class Source;
    struct Events;

    explicit WaylandClipboard(wl_display *display) : m_display(display) {}
    bool start();
    void run();
    // Handles what comes in until `file` can be read. False after `limit`, and when it has to stop.
    bool waitFor(int file, const QDeadlineTimer &limit);
    // False when there was none.
    bool answerRequest();
    void setCurrent(QClipboard::Mode mode, ext_data_control_offer_v1 *offer);
    static size_t indexOf(QClipboard::Mode mode) { return mode == QClipboard::Selection ? 1 : 0; }

    wl_display *m_display;
    ext_data_control_device_v1 *m_device = nullptr;
    std::thread m_thread;
    int m_wake = -1;

    // Of the thread.
    QHash<ext_data_control_offer_v1 *, QStringList> m_announced;
    std::array<Offer, 2> m_current;
    quint64 m_offers = 0;
    quint64 m_reported = 0;
    bool m_broken = false;

    QMutex m_mutex;
    std::array<std::optional<CopyReader::Wants>, 2> m_requests;
    bool m_stopping = false;
};
