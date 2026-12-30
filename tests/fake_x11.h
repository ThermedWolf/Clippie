#pragma once

#include <QHash>
#include <QProcess>
#include <QStandardPaths>
#include <atomic>
#include <cstdlib>
#include <functional>
#include <poll.h>
#include <thread>
#include <xcb/xcb.h>

// An X server without a screen, and an app that has something on its clipboard.
class FakeX11 {
public:
    // Gives the next part each time, and an empty one at the end.
    using Parts = std::function<QByteArray()>;

    static bool isInstalled() { return !QStandardPaths::findExecutable("Xvfb").isEmpty(); }

    FakeX11() {
        m_oldDisplay = qgetenv("DISPLAY");
        m_server.start("Xvfb", {"-displayfd", "1", "-screen", "0", "64x64x24", "-nolisten", "tcp"});
        while (!m_server.canReadLine() && m_server.waitForReadyRead(20000)) {}
        qputenv("DISPLAY", ":" + m_server.readLine().trimmed());
    }
    ~FakeX11() {
        stop();
        m_server.kill();
        m_server.waitForFinished();
        if (m_oldDisplay.isNull())
            qunsetenv("DISPLAY");
        else
            qputenv("DISPLAY", m_oldDisplay);
    }

    void copy(const QHash<QByteArray, QByteArray> &formats, const QHash<QByteArray, Parts> &inParts = {}) {
        stop();
        m_stopping = false;
        std::atomic<bool> owns = false;
        m_app = std::thread([this, formats, inParts, &owns] { run(formats, inParts, owns); });
        while (!owns)
            std::this_thread::yield();
    }

private:
    static xcb_atom_t atom(xcb_connection_t *connection, const QByteArray &name) {
        auto *reply = xcb_intern_atom_reply(connection, xcb_intern_atom(connection, false, uint16_t(name.size()), name), nullptr);
        const xcb_atom_t atom = reply->atom;
        std::free(reply);
        return atom;
    }

    void stop() {
        m_stopping = true;
        if (m_app.joinable())
            m_app.join();
    }

    void run(const QHash<QByteArray, QByteArray> &formats, const QHash<QByteArray, Parts> &inParts, std::atomic<bool> &owns) {
        xcb_connection_t *connection = xcb_connect(nullptr, nullptr);
        const xcb_screen_t *screen = xcb_setup_roots_iterator(xcb_get_setup(connection)).data;
        const xcb_window_t window = xcb_generate_id(connection);
        xcb_create_window(connection, 0, window, screen->root, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, 0, nullptr);
        QHash<xcb_atom_t, QByteArray> whole;
        QHash<xcb_atom_t, Parts> parts;
        QList<xcb_atom_t> targets;
        for (auto format = formats.cbegin(); format != formats.cend(); ++format)
            whole[targets.emplaceBack(atom(connection, format.key()))] = *format;
        for (auto format = inParts.cbegin(); format != inParts.cend(); ++format)
            parts[targets.emplaceBack(atom(connection, format.key()))] = *format;
        const xcb_atom_t targetsAtom = atom(connection, "TARGETS");
        const xcb_atom_t partsAtom = atom(connection, "INCR");
        xcb_set_selection_owner(connection, window, atom(connection, "CLIPBOARD"), XCB_CURRENT_TIME);
        atom(connection, "CLIPBOARD"); // Waits until the server has done that.
        owns = true;

        xcb_selection_request_event_t sending{};
        while (!m_stopping) {
            xcb_flush(connection);
            pollfd file{xcb_get_file_descriptor(connection), POLLIN, 0};
            poll(&file, 1, 20);
            while (xcb_generic_event_t *event = xcb_poll_for_event(connection)) {
                const int type = event->response_type & 0x7f;
                if (type == XCB_SELECTION_REQUEST) {
                    const auto request = *reinterpret_cast<xcb_selection_request_event_t *>(event);
                    if (request.target == targetsAtom) {
                        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, request.requestor, request.property, XCB_ATOM_ATOM, 32,
                                            uint32_t(targets.size()), targets.constData());
                    } else if (parts.contains(request.target)) {
                        sending = request;
                        const uint32_t events = XCB_EVENT_MASK_PROPERTY_CHANGE;
                        xcb_change_window_attributes(connection, request.requestor, XCB_CW_EVENT_MASK, &events);
                        const uint32_t least = 1;
                        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, request.requestor, request.property, partsAtom, 32, 1, &least);
                    } else {
                        const QByteArray data = whole.value(request.target);
                        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, request.requestor, request.property, request.target, 8,
                                            uint32_t(data.size()), data.constData());
                    }
                    xcb_selection_notify_event_t answer{};
                    answer.response_type = XCB_SELECTION_NOTIFY;
                    answer.requestor = request.requestor;
                    answer.selection = request.selection;
                    answer.target = request.target;
                    answer.property = request.property;
                    xcb_send_event(connection, false, request.requestor, 0, reinterpret_cast<const char *>(&answer));
                } else if (type == XCB_PROPERTY_NOTIFY) {
                    const auto *change = reinterpret_cast<xcb_property_notify_event_t *>(event);
                    if (sending.requestor && change->state == XCB_PROPERTY_DELETE && change->atom == sending.property) {
                        const QByteArray part = parts[sending.target]();
                        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, sending.requestor, sending.property, sending.target, 8,
                                            uint32_t(part.size()), part.constData());
                        if (part.isEmpty())
                            sending = {};
                    }
                }
                std::free(event);
            }
        }
        xcb_disconnect(connection);
    }

    QByteArray m_oldDisplay;
    QProcess m_server;
    std::atomic<bool> m_stopping = false;
    std::thread m_app;
};
