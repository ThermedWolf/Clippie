#pragma once

#include <QByteArray>
#include <QHash>
#include <QMutex>
#include <QTemporaryDir>
#include <atomic>
#include <csignal>
#include <fcntl.h>
#include <functional>
#include <sys/eventfd.h>
#include <thread>
#include <unistd.h>
#include <wayland-server.h>

#include "ext-data-control-v1-server.h"

// A desktop with nothing but a clipboard. What is on it can be anything, also data
// without an end, and it never touches the clipboard of the user.
class FakeWayland {
public:
    // Writes the copy to a file it then closes. Runs on a thread of its own.
    using Writer = std::function<void(int file)>;
    using Formats = QHash<QByteArray, Writer>;

    FakeWayland() : m_display(wl_display_create()) {
        signal(SIGPIPE, SIG_IGN); // Clippie stops reading what is too large.
        m_oldFolder = qgetenv("XDG_RUNTIME_DIR");
        m_oldDisplay = qgetenv("WAYLAND_DISPLAY");
        qputenv("XDG_RUNTIME_DIR", m_folder.path().toUtf8());
        qputenv("WAYLAND_DISPLAY", "fake");
        wl_display_add_socket(m_display, "fake");
        wl_global_create(m_display, &wl_seat_interface, 1, this, [](wl_client *client, void *, uint32_t version, uint32_t id) {
            wl_resource_create(client, &wl_seat_interface, int(version), id);
        });
        wl_global_create(m_display, &ext_data_control_manager_v1_interface, 1, this, &FakeWayland::bindManager);
        m_wake = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        wl_event_loop_add_fd(wl_display_get_event_loop(m_display), m_wake, WL_EVENT_READABLE, &FakeWayland::wake, this);
        m_thread = std::thread([this] { wl_display_run(m_display); });
    }

    ~FakeWayland() {
        m_ending = true;
        eventfd_write(m_wake, 1);
        m_thread.join();
        wl_display_destroy_clients(m_display);
        wl_display_destroy(m_display);
        ::close(m_wake);
        qputenv("XDG_RUNTIME_DIR", m_oldFolder);
        if (m_oldDisplay.isNull())
            qunsetenv("WAYLAND_DISPLAY");
        else
            qputenv("WAYLAND_DISPLAY", m_oldDisplay);
    }

    void copy(const Formats &formats) {
        {
            const QMutexLocker lock(&m_mutex);
            m_formats = formats;
        }
        eventfd_write(m_wake, 1);
    }

    static Writer writes(const QByteArray &data) {
        return [data](int file) {
            for (qsizetype written = 0; written < data.size();) {
                const ssize_t length = ::write(file, data.constData() + written, size_t(data.size() - written));
                if (length <= 0)
                    break;
                written += length;
            }
            ::close(file);
        };
    }

private:
    static FakeWayland *of(wl_resource *resource) { return static_cast<FakeWayland *>(wl_resource_get_user_data(resource)); }

    static void bindManager(wl_client *client, void *data, uint32_t version, uint32_t id) {
        static const struct ext_data_control_manager_v1_interface manager {
            .create_data_source = [](wl_client *, wl_resource *, uint32_t) {},
            .get_data_device =
                [](wl_client *client, wl_resource *resource, uint32_t id, wl_resource *) {
                    of(resource)->m_device = wl_resource_create(client, &ext_data_control_device_v1_interface, 1, id);
                    of(resource)->offer();
                },
            .destroy = [](wl_client *, wl_resource *) {},
        };
        wl_resource *resource = wl_resource_create(client, &ext_data_control_manager_v1_interface, int(version), id);
        wl_resource_set_implementation(resource, &manager, data, nullptr);
    }

    static int wake(int file, uint32_t, void *data) {
        auto *self = static_cast<FakeWayland *>(data);
        eventfd_t ignored;
        eventfd_read(file, &ignored);
        if (self->m_ending)
            wl_display_terminate(self->m_display);
        else
            self->offer();
        return 0;
    }

    void offer() {
        static const struct ext_data_control_offer_v1_interface offers {
            .receive =
                [](wl_client *, wl_resource *resource, const char *format, int32_t file) {
                    auto *formats = static_cast<Formats *>(wl_resource_get_user_data(resource));
                    std::thread(formats->value(format, [](int unknown) { ::close(unknown); }), file).detach();
                },
            .destroy = [](wl_client *, wl_resource *resource) { wl_resource_destroy(resource); },
        };
        const QMutexLocker lock(&m_mutex);
        if (!m_device || m_formats.isEmpty())
            return;
        wl_resource *resource = wl_resource_create(wl_resource_get_client(m_device), &ext_data_control_offer_v1_interface, 1, 0);
        wl_resource_set_implementation(resource, &offers, new Formats(m_formats),
                                       [](wl_resource *gone) { delete static_cast<Formats *>(wl_resource_get_user_data(gone)); });
        ext_data_control_device_v1_send_data_offer(m_device, resource);
        for (auto format = m_formats.cbegin(); format != m_formats.cend(); ++format)
            ext_data_control_offer_v1_send_offer(resource, format.key().constData());
        ext_data_control_device_v1_send_selection(m_device, resource);
    }

    QTemporaryDir m_folder;
    QByteArray m_oldFolder;
    QByteArray m_oldDisplay;
    wl_display *m_display;
    wl_resource *m_device = nullptr;
    int m_wake = -1;
    std::atomic<bool> m_ending = false;
    QMutex m_mutex;
    Formats m_formats;
    std::thread m_thread;
};
