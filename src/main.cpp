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
#include "platform/quit_signals.h"
#include "platform/single_instance.h"
#include "platform/text_paster.h"

Q_IMPORT_QML_PLUGIN(ClippiePlugin)

namespace {

constexpr auto HistoryCommand = "history";
constexpr auto QuitCommand = "quit";
// The app below needs a moment to get the keyboard back after the bar closes.
constexpr int FocusReturnMs = 150;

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

    quitOnTerminationSignals(app);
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
    TextPaster paster(clipboard);
    Theme theme;

    bar.setClipCount(history.count());
    QObject::connect(&history, &HistoryModel::countChanged, &bar, [&] { bar.setClipCount(history.count()); });
    QObject::connect(&clipboard, &ClipboardMonitor::textCopied, &history, &HistoryModel::add);
    QObject::connect(&shortcuts, &HyprlandShortcuts::historyRequested, &bar, &BarController::toggleHistory);
    QObject::connect(&bar, &BarController::chosen, &clipboard, [&](int index) {
        const QString text = history.textAt(index);
        if (text.isEmpty())
            return;
        clipboard.setText(text);
        QTimer::singleShot(FocusReturnMs, &paster, [&paster, text] { paster.paste(text); });
    });
    QObject::connect(&shortcuts, &HyprlandShortcuts::pasteRequested, &paster, [&](int index) {
        const QString text = history.textAt(index);
        const int delay = bar.browsing() ? FocusReturnMs : 0;
        bar.close();
        QTimer::singleShot(delay, &paster, [&paster, text] { paster.paste(text); });
    });
    QObject::connect(&shortcuts, &HyprlandShortcuts::dragStarted, &clipboard, &ClipboardMonitor::beginSelection);
    QObject::connect(&shortcuts, &HyprlandShortcuts::dragFinished, &clipboard, &ClipboardMonitor::finishSelection);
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
        {"paster", QVariant::fromValue(&paster)},
        {"theme", QVariant::fromValue(&theme)},
    });
    engine.loadFromModule("Clippie", "Main");
    return engine.rootObjects().isEmpty() ? 1 : app.exec();
}
