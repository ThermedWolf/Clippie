#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QStandardPaths>
#include <QtQml/qqmlextensionplugin.h>

#include "core/bar_controller.h"
#include "core/history_model.h"
#include "core/history_store.h"
#include "core/theme.h"
#include "platform/clipboard_monitor.h"
#include "platform/hyprland_shortcuts.h"
#include "platform/single_instance.h"

Q_IMPORT_QML_PLUGIN(ClippiePlugin)

namespace {

constexpr auto HistoryCommand = "history";
constexpr auto QuitCommand = "quit";

QString socketName() {
#ifdef Q_OS_WIN
    return QStringLiteral("clippie-") + qEnvironmentVariable("USERNAME");
#else
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/clippie.sock");
#endif
}

QString historyPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/history.db");
}

QByteArray commandFromArguments(const QCoreApplication &app) {
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Clipboard history in a bar at the top of your screen."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption history(QStringLiteral("history"), QStringLiteral("Show or hide the history (default)."));
    const QCommandLineOption quit(QStringLiteral("quit"), QStringLiteral("Quit the running Clippie."));
    parser.addOptions({history, quit});
    parser.process(app);
    return parser.isSet(quit) ? QuitCommand : HistoryCommand;
}

} // namespace

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("clippie"));
    app.setApplicationVersion(QStringLiteral(CLIPPIE_VERSION));
    app.setDesktopFileName(QStringLiteral("clippie"));
    // The click-away layer closes and reopens; that must never end the app.
    app.setQuitOnLastWindowClosed(false);

    const QByteArray command = commandFromArguments(app);
    if (SingleInstance::sendToRunning(socketName(), command) || command == QuitCommand)
        return 0;

    SingleInstance instance(socketName());
    if (!instance.listen())
        qWarning("could not open the command socket; a second Clippie may start");

    HistoryStore store;
    const bool storeOpened = store.open(historyPath());
    HistoryModel history(store);
    if (!storeOpened) {
        qWarning("history: %s", qPrintable(store.lastError()));
        history.setProblem(QCoreApplication::translate("main", "Your saved history could not be opened."));
    }
    BarController bar;
    ClipboardMonitor clipboard;
    HyprlandShortcuts shortcuts;
    Theme theme;

    bar.setClipCount(history.count());
    QObject::connect(&history, &HistoryModel::countChanged, &bar, [&] { bar.setClipCount(history.count()); });
    QObject::connect(&clipboard, &ClipboardMonitor::textCopied, &history, &HistoryModel::add);
    QObject::connect(&shortcuts, &HyprlandShortcuts::historyRequested, &bar, &BarController::toggleHistory);
    QObject::connect(&bar, &BarController::chosen, &clipboard, [&](int index) {
        if (const QString text = history.textAt(index); !text.isEmpty())
            clipboard.setText(text);
    });
    QObject::connect(&instance, &SingleInstance::commandReceived, &app, [&](const QByteArray &received) {
        if (received == QuitCommand)
            app.quit();
        else if (received == HistoryCommand)
            bar.toggleHistory();
    });

    QQmlApplicationEngine engine;
    engine.setInitialProperties({
        {"history", QVariant::fromValue(&history)},
        {"controller", QVariant::fromValue(&bar)},
        {"clipboard", QVariant::fromValue(&clipboard)},
        {"shortcuts", QVariant::fromValue(&shortcuts)},
        {"theme", QVariant::fromValue(&theme)},
    });
    engine.loadFromModule("Clippie", "Main");
    return engine.rootObjects().isEmpty() ? 1 : app.exec();
}
