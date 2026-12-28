#include "quit_signals.h"

#include <QCoreApplication>

#ifdef Q_OS_UNIX
#include <QSocketNotifier>
#include <csignal>
#include <fcntl.h>
#include <unistd.h>

namespace {

int signalPipe[2] = {-1, -1};

// Only async-signal-safe calls are allowed here, so it just wakes the event loop.
void wakeEventLoop(int) {
    const char byte = 0;
    [[maybe_unused]] const ssize_t written = write(signalPipe[1], &byte, 1);
}

} // namespace

void quitOnTerminationSignals(QCoreApplication &app) {
    if (pipe2(signalPipe, O_CLOEXEC | O_NONBLOCK) != 0) {
        qWarning("could not watch for termination signals");
        return;
    }
    auto *notifier = new QSocketNotifier(signalPipe[0], QSocketNotifier::Read, &app);
    QObject::connect(notifier, &QSocketNotifier::activated, &app, &QCoreApplication::quit);
    for (const int number : {SIGTERM, SIGINT, SIGHUP})
        std::signal(number, wakeEventLoop);
}
#else
void quitOnTerminationSignals(QCoreApplication &) {}
#endif
