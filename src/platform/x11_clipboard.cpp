#include "x11_clipboard.h"

#include <QDeadlineTimer>
#include <QHash>
#include <cstdlib>
#include <memory>
#include <poll.h>
#include <xcb/xcb.h>

#include "system_clipboard.h"

namespace {

constexpr int SilenceLimitMs = 3000;
constexpr int ReadLimitMs = 15000;
// How soon it notices that something newer was copied. Only while it reads.
constexpr int LookUpMs = 200;
constexpr uint32_t MostFormats = 200;

template <typename T>
struct Free {
    void operator()(T *memory) const { std::free(memory); }
};
template <typename T>
using Owned = std::unique_ptr<T, Free<T>>;

// One look at the clipboard. The connection ends with it, and so does whatever an app is
// still sending.
class Source : public CopySource {
public:
    Source(const char *selection, const std::function<bool()> &isCurrent)
        : m_isCurrent(isCurrent), m_connection(xcb_connect(nullptr, nullptr)) {
        if (xcb_connection_has_error(m_connection))
            return;
        const xcb_screen_t *screen = xcb_setup_roots_iterator(xcb_get_setup(m_connection)).data;
        m_window = xcb_generate_id(m_connection);
        const uint32_t events = XCB_EVENT_MASK_PROPERTY_CHANGE;
        xcb_create_window(m_connection, 0, m_window, screen->root, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY,
                          XCB_COPY_FROM_PARENT, XCB_CW_EVENT_MASK, &events);
        m_selection = atom(selection);
        m_property = atom("CLIPPIE_COPY");
        m_parts = atom("INCR");
        findFormats();
    }
    ~Source() override { xcb_disconnect(m_connection); }

    QStringList formats() override { return m_formats.keys(); }

    Piece read(const QString &format, qsizetype limit) override {
        const auto target = m_formats.constFind(format);
        return target == m_formats.constEnd() ? Piece{} : read(*target, limit);
    }

private:
    xcb_atom_t atom(const char *name) {
        const Owned<xcb_intern_atom_reply_t> reply(
            xcb_intern_atom_reply(m_connection, xcb_intern_atom(m_connection, false, uint16_t(qstrlen(name)), name), nullptr));
        return reply ? reply->atom : xcb_atom_t(XCB_ATOM_NONE);
    }

    void findFormats() {
        const Piece targets = read(atom("TARGETS"), MostFormats * sizeof(xcb_atom_t));
        const auto *atoms = reinterpret_cast<const xcb_atom_t *>(targets.data.constData());
        for (qsizetype i = 0; i < targets.data.size() / qsizetype(sizeof(xcb_atom_t)); ++i) {
            const Owned<xcb_get_atom_name_reply_t> name(
                xcb_get_atom_name_reply(m_connection, xcb_get_atom_name(m_connection, atoms[i]), nullptr));
            if (name)
                m_formats.insert(QString::fromUtf8(xcb_get_atom_name_name(name.get()), xcb_get_atom_name_name_length(name.get())), atoms[i]);
        }
    }

    Piece read(xcb_atom_t target, qsizetype limit) {
        if (xcb_connection_has_error(m_connection))
            return {};
        m_limit = QDeadlineTimer(ReadLimitMs);
        xcb_delete_property(m_connection, m_window, m_property);
        xcb_convert_selection(m_connection, m_window, m_selection, target, m_property, XCB_CURRENT_TIME);
        const Owned<xcb_generic_event_t> answer = waitFor(
            [](const xcb_generic_event_t &event) { return (event.response_type & 0x7f) == XCB_SELECTION_NOTIFY; });
        if (!answer || reinterpret_cast<const xcb_selection_notify_event_t *>(answer.get())->property == XCB_ATOM_NONE)
            return {};

        Piece piece;
        xcb_atom_t type = XCB_ATOM_NONE;
        piece.end = takePart(piece.data, limit, type);
        if (type != m_parts)
            return piece;
        return readParts(limit);
    }

    // A large copy comes in parts: each time the property is deleted, the next one is set.
    Piece readParts(qsizetype limit) {
        const auto hasPart = [this](const xcb_generic_event_t &event) {
            const auto &change = reinterpret_cast<const xcb_property_notify_event_t &>(event);
            return (event.response_type & 0x7f) == XCB_PROPERTY_NOTIFY && change.atom == m_property
                && change.state == XCB_PROPERTY_NEW_VALUE;
        };
        Piece piece;
        while (waitFor(hasPart)) {
            const qsizetype before = piece.data.size();
            xcb_atom_t type = XCB_ATOM_NONE;
            const Piece::End end = takePart(piece.data, limit, type);
            if (end != Piece::Complete)
                return {{}, end};
            if (piece.data.size() == before && type != XCB_ATOM_NONE) {
                piece.end = Piece::Complete;
                return piece;
            }
        }
        return {};
    }

    // Asks for no more than fits, so the server never sends more either.
    Piece::End takePart(QByteArray &data, qsizetype limit, xcb_atom_t &type) {
        const uint32_t words = uint32_t((limit - data.size()) / 4 + 1);
        const Owned<xcb_get_property_reply_t> part(xcb_get_property_reply(
            m_connection, xcb_get_property(m_connection, true, m_window, m_property, XCB_GET_PROPERTY_TYPE_ANY, 0, words), nullptr));
        if (!part)
            return Piece::Failed;
        type = part->type;
        const int length = xcb_get_property_value_length(part.get());
        if (part->bytes_after > 0 || data.size() + length > limit)
            return Piece::TooLarge;
        data.append(static_cast<const char *>(xcb_get_property_value(part.get())), length);
        return Piece::Complete;
    }

    template <typename Accepts>
    Owned<xcb_generic_event_t> waitFor(const Accepts &accepts) {
        const QDeadlineTimer silence = std::min(m_limit, QDeadlineTimer(SilenceLimitMs));
        xcb_flush(m_connection);
        while (m_isCurrent() && !silence.hasExpired() && !xcb_connection_has_error(m_connection)) {
            while (Owned<xcb_generic_event_t> event{xcb_poll_for_event(m_connection)})
                if (accepts(*event))
                    return event;
            pollfd file{xcb_get_file_descriptor(m_connection), POLLIN, 0};
            poll(&file, 1, LookUpMs);
        }
        return nullptr;
    }

    std::function<bool()> m_isCurrent;
    xcb_connection_t *m_connection;
    xcb_window_t m_window = XCB_WINDOW_NONE;
    xcb_atom_t m_selection = XCB_ATOM_NONE;
    xcb_atom_t m_property = XCB_ATOM_NONE;
    xcb_atom_t m_parts = XCB_ATOM_NONE;
    QDeadlineTimer m_limit;
    QHash<QString, xcb_atom_t> m_formats;
};

} // namespace

X11Clipboard::X11Clipboard(QObject *parent) : ClipboardReader(parent) {
    m_thread.setMaxThreadCount(1);
    auto *clipboard = systemClipboard();
    connect(clipboard, &std::remove_pointer_t<decltype(clipboard)>::changed, this, [this](QClipboard::Mode mode) {
        if (mode == QClipboard::FindBuffer)
            return;
        ++m_last[mode == QClipboard::Selection];
        emit changed(mode);
    });
}

X11Clipboard::~X11Clipboard() {
    for (std::atomic<int> &last : m_last)
        ++last;
    m_thread.waitForDone();
}

void X11Clipboard::read(QClipboard::Mode mode, const CopyReader::Wants &wants) {
    std::atomic<int> &last = m_last[mode == QClipboard::Selection];
    m_thread.start([this, mode, wants, &last, request = ++last] {
        const auto isCurrent = [&last, request] { return last == request; };
        if (!isCurrent())
            return;
        Source source(mode == QClipboard::Selection ? "PRIMARY" : "CLIPBOARD", isCurrent);
        FoundCopy copy = CopyReader::read(source, wants);
        copy.measure();
        if (isCurrent())
            emit found(mode, copy);
    });
}
