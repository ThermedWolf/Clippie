#include "wayland_clipboard.h"

#include <QScopeGuard>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <utility>
#include <wayland-client.h>

#include "ext-data-control-v1-client.h"

namespace {

// Between two parts of a copy, and for all of it.
constexpr int SilenceLimitMs = 3000;
constexpr int ReadLimitMs = 15000;
// An app offers a few dozen formats at most.
constexpr qsizetype MostFormats = 200;

struct Globals {
    ext_data_control_manager_v1 *manager = nullptr;
    wl_seat *seat = nullptr;
};

const wl_registry_listener RegistryListener{
    .global =
        [](void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t) {
            auto *globals = static_cast<Globals *>(data);
            if (!globals->manager && std::strcmp(interface, ext_data_control_manager_v1_interface.name) == 0)
                globals->manager = static_cast<ext_data_control_manager_v1 *>(
                    wl_registry_bind(registry, name, &ext_data_control_manager_v1_interface, 1));
            else if (!globals->seat && std::strcmp(interface, wl_seat_interface.name) == 0)
                globals->seat = static_cast<wl_seat *>(wl_registry_bind(registry, name, &wl_seat_interface, 1));
        },
    .global_remove = [](void *, wl_registry *, uint32_t) {},
};

} // namespace

struct WaylandClipboard::Events {
    static WaylandClipboard *of(void *data) { return static_cast<WaylandClipboard *>(data); }

    static constexpr ext_data_control_offer_v1_listener Offer{
        .offer =
            [](void *data, ext_data_control_offer_v1 *offer, const char *format) {
                const auto formats = of(data)->m_announced.find(offer);
                if (formats != of(data)->m_announced.end() && formats->size() < MostFormats)
                    formats->append(QString::fromUtf8(format));
            },
    };
    static constexpr ext_data_control_device_v1_listener Device{
        .data_offer =
            [](void *data, ext_data_control_device_v1 *, ext_data_control_offer_v1 *offer) {
                of(data)->m_announced.insert(offer, {});
                ext_data_control_offer_v1_add_listener(offer, &Offer, data);
            },
        .selection = [](void *data, ext_data_control_device_v1 *,
                        ext_data_control_offer_v1 *offer) { of(data)->setCurrent(QClipboard::Clipboard, offer); },
        .finished = [](void *data, ext_data_control_device_v1 *) { of(data)->m_broken = true; },
        .primary_selection = [](void *data, ext_data_control_device_v1 *,
                                ext_data_control_offer_v1 *offer) { of(data)->setCurrent(QClipboard::Selection, offer); },
    };
};

// One offer, for as long as it is the newest.
class WaylandClipboard::Source : public CopySource {
public:
    Source(WaylandClipboard &clipboard, QClipboard::Mode mode)
        : m_clipboard(clipboard), m_offer(clipboard.m_current[indexOf(mode)]), m_mode(mode) {}

    bool isCurrent() const { return m_clipboard.m_current[indexOf(m_mode)].number == m_offer.number && !m_clipboard.m_broken; }
    quint64 number() const { return m_offer.number; }
    QStringList formats() override { return m_offer.formats; }

    Piece read(const QString &format, qsizetype limit) override {
        int ends[2];
        if (!isCurrent() || !m_offer.handle || pipe2(ends, O_CLOEXEC) != 0)
            return {};
        const auto close = qScopeGuard([&] { ::close(ends[0]); });
        ext_data_control_offer_v1_receive(m_offer.handle, format.toUtf8().constData(), ends[1]);
        ::close(ends[1]);
        fcntl(ends[0], F_SETFL, O_NONBLOCK);

        Piece piece;
        const QDeadlineTimer wholeLimit(ReadLimitMs);
        char part[64 * 1024];
        while (m_clipboard.waitFor(ends[0], std::min(wholeLimit, QDeadlineTimer(SilenceLimitMs))) && isCurrent()) {
            const ssize_t length = ::read(ends[0], part, sizeof part);
            if (length < 0 && (errno == EINTR || errno == EAGAIN))
                continue;
            if (length < 0)
                break;
            if (length == 0) {
                piece.end = Piece::Complete;
                return piece;
            }
            if (piece.data.size() + length > limit)
                return {{}, Piece::TooLarge};
            piece.data.append(part, length);
        }
        return {};
    }

private:
    WaylandClipboard &m_clipboard;
    const Offer m_offer;
    const QClipboard::Mode m_mode;
};

std::unique_ptr<WaylandClipboard> WaylandClipboard::connect() {
    wl_display *display = wl_display_connect(nullptr);
    if (!display)
        return nullptr;
    std::unique_ptr<WaylandClipboard> clipboard(new WaylandClipboard(display));
    return clipboard->start() ? std::move(clipboard) : nullptr;
}

bool WaylandClipboard::start() {
    Globals globals;
    wl_registry *registry = wl_display_get_registry(m_display);
    wl_registry_add_listener(registry, &RegistryListener, &globals);
    wl_display_roundtrip(m_display);
    m_wake = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (!globals.manager || !globals.seat || m_wake < 0)
        return false;
    m_device = ext_data_control_manager_v1_get_data_device(globals.manager, globals.seat);
    ext_data_control_device_v1_add_listener(m_device, &Events::Device, this);
    m_thread = std::thread(&WaylandClipboard::run, this);
    return true;
}

WaylandClipboard::~WaylandClipboard() {
    if (m_thread.joinable()) {
        {
            const QMutexLocker lock(&m_mutex);
            m_stopping = true;
        }
        eventfd_write(m_wake, 1);
        m_thread.join();
    }
    if (m_wake >= 0)
        ::close(m_wake);
    // Ends everything that was made on it.
    wl_display_disconnect(m_display);
}

void WaylandClipboard::read(QClipboard::Mode mode, const CopyReader::Wants &wants) {
    {
        const QMutexLocker lock(&m_mutex);
        m_requests[indexOf(mode)] = wants;
    }
    eventfd_write(m_wake, 1);
}

void WaylandClipboard::run() {
    for (;;) {
        if (!answerRequest())
            waitFor(-1, QDeadlineTimer(QDeadlineTimer::Forever));
        {
            const QMutexLocker lock(&m_mutex);
            if (m_stopping)
                return;
        }
        if (m_broken) {
            qWarning("clipboard: the connection with the desktop is lost");
            return;
        }
    }
}

bool WaylandClipboard::waitFor(int file, const QDeadlineTimer &limit) {
    while (wl_display_prepare_read(m_display) != 0)
        if (wl_display_dispatch_pending(m_display) < 0) {
            m_broken = true;
            return false;
        }
    wl_display_flush(m_display);
    // poll() skips a file of -1.
    pollfd files[]{{wl_display_get_fd(m_display), POLLIN, 0}, {m_wake, POLLIN, 0}, {file, POLLIN, 0}};
    int ready;
    do {
        ready = poll(files, std::size(files), int(limit.remainingTime()));
    } while (ready < 0 && errno == EINTR);
    const int received = ready > 0 && files[0].revents ? wl_display_read_events(m_display) : (wl_display_cancel_read(m_display), 0);
    if (ready < 0 || received < 0 || wl_display_dispatch_pending(m_display) < 0) {
        m_broken = true;
        return false;
    }
    eventfd_t ignored;
    eventfd_read(m_wake, &ignored);
    const QMutexLocker lock(&m_mutex);
    return ready > 0 && !m_stopping;
}

bool WaylandClipboard::answerRequest() {
    for (const QClipboard::Mode mode : {QClipboard::Clipboard, QClipboard::Selection}) {
        std::optional<CopyReader::Wants> wants;
        {
            const QMutexLocker lock(&m_mutex);
            wants = std::exchange(m_requests[indexOf(mode)], std::nullopt);
        }
        if (!wants)
            continue;
        Source source(*this, mode);
        // Asked for an older copy, but this one was there already.
        if (mode == QClipboard::Clipboard && m_reported == source.number())
            return true;
        FoundCopy copy = CopyReader::read(source, *wants);
        copy.measure();
        // Otherwise there is something newer, and changed() was sent for that.
        if (!source.isCurrent())
            return true;
        if (mode == QClipboard::Clipboard)
            m_reported = source.number();
        emit found(mode, copy);
        return true;
    }
    return false;
}

void WaylandClipboard::setCurrent(QClipboard::Mode mode, ext_data_control_offer_v1 *offer) {
    Offer &current = m_current[indexOf(mode)];
    if (current.handle)
        ext_data_control_offer_v1_destroy(current.handle);
    current = {offer, m_announced.take(offer), ++m_offers};
    emit changed(mode);
}
