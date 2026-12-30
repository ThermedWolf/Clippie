#include <QCommandLineParser>
#include <QGuiApplication>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QSysInfo>
#include <QtQml/qqmlextensionplugin.h>
#include <memory>
#ifdef Q_OS_LINUX
#include <sys/resource.h>
#endif

#include "core/bar_controller.h"
#include "core/history_model.h"
#include "core/history_store.h"
#include "core/image_previews.h"
#include "core/settings.h"
#include "core/theme.h"
#include "core/translator.h"
#include "platform/autostart.h"
#include "platform/clipboard_monitor.h"
#include "platform/firewall.h"
#include "platform/history_key.h"
#include "platform/quit_signals.h"
#include "platform/single_instance.h"
#include "platform/this_computer.h"
#include "platform/updater.h"
#include "sync/device_sync.h"
#include "sync/share_picker.h"
#ifdef Q_OS_WIN
#include "platform/windows_paster.h"
#include "platform/windows_shortcuts.h"
#else
#include "platform/gnome_colors.h"
#include "platform/gnome_paster.h"
#include "platform/gnome_shell.h"
#include "platform/gnome_shortcuts.h"
#include "platform/hyprland_paster.h"
#include "platform/hyprland_shortcuts.h"
#endif

Q_IMPORT_QML_PLUGIN(ClippiePlugin)

namespace {

constexpr auto HistoryCommand = "history";
constexpr auto SettingsCommand = "settings";
constexpr auto QuitCommand = "quit";
// The app below needs a moment to get the keyboard back after the bar closes.
constexpr int FocusReturnMs = 150;

// A crash report holds the memory of the program, with the private copies in it, and
// Linux may save it to disk.
void leaveNoCrashReports() {
#ifdef Q_OS_LINUX
    // At 1, the kernel does not even start the program that collects crashes; at 0 it does.
    // PR_SET_DUMPABLE would work too, but then the desktop portal refuses Clippie.
    constexpr rlimit nothing{1, 1};
    if (setrlimit(RLIMIT_CORE, &nothing) != 0)
        qWarning("crash reports could not be turned off");
#endif
}

// GNOME lets a Wayland app neither place its windows nor see the clipboard while another
// app is active. An app on XWayland can do both.
void chooseWindowSystem() {
#ifdef Q_OS_LINUX
    if (GnomeShell::isDesktop() && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && !qEnvironmentVariableIsEmpty("DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "xcb");
#endif
}

std::unique_ptr<Shortcuts> desktopShortcuts() {
#ifdef Q_OS_WIN
    return std::make_unique<WindowsShortcuts>();
#else
    if (GnomeShell *shell = GnomeShell::instance())
        return std::make_unique<GnomeShortcuts>(*shell);
    return std::make_unique<HyprlandShortcuts>();
#endif
}

std::unique_ptr<TextPaster> desktopPaster(ClipboardMonitor &clipboard) {
#ifdef Q_OS_WIN
    return std::make_unique<WindowsPaster>(clipboard);
#else
    if (GnomeShell *shell = GnomeShell::instance())
        return std::make_unique<GnomePaster>(*shell, clipboard);
    return std::make_unique<HyprlandPaster>(clipboard);
#endif
}

// GNOME switches workspaces with Ctrl+Alt and the arrow keys.
QString defaultBarKey() {
#ifdef Q_OS_LINUX
    if (GnomeShell::isDesktop())
        return QStringLiteral("Space");
#endif
    return QStringLiteral("Down");
}

QString socketName() {
#ifdef Q_OS_WIN
    return QStringLiteral("clippie-") + qEnvironmentVariable("USERNAME");
#else
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/clippie.sock");
#endif
}

QString lockPath() {
#ifdef Q_OS_WIN
    const auto place = QStandardPaths::TempLocation;
#else
    const auto place = QStandardPaths::RuntimeLocation;
#endif
    return QStandardPaths::writableLocation(place) + QStringLiteral("/clippie.lock");
}

// Set by tests. On Linux they use XDG_DATA_HOME and XDG_CONFIG_HOME, but
// Windows has no such variables.
QString testProfile() {
    return qEnvironmentVariable("CLIPPIE_PROFILE_DIR");
}

QString dataFolder() {
    return testProfile().isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) : testProfile();
}

QString settingsPath() {
    if (!testProfile().isEmpty())
        return testProfile() + QStringLiteral("/settings.ini");
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/clippie/settings.ini");
}

QByteArray commandFromArguments(const QCoreApplication &app) {
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Clipboard history in a bar at the edge of your screen."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption history(QStringLiteral("history"), QStringLiteral("Show or hide the history (default)."));
    const QCommandLineOption quit(QStringLiteral("quit"), QStringLiteral("Quit the running Clippie."));
    const QCommandLineOption settings(QStringLiteral("settings"), QStringLiteral("Open the settings."));
    parser.addOptions({history, settings, quit});
    parser.process(app);
    if (parser.isSet(quit))
        return QuitCommand;
    return parser.isSet(settings) ? SettingsCommand : HistoryCommand;
}

} // namespace

int main(int argc, char *argv[]) {
    leaveNoCrashReports();
    chooseWindowSystem();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("clippie"));
    app.setApplicationVersion(QStringLiteral(CLIPPIE_VERSION));
    app.setDesktopFileName(QStringLiteral("clippie"));
    // The click-away layer closes and reopens; that must never end the app.
    app.setQuitOnLastWindowClosed(false);

    const QByteArray command = commandFromArguments(app);
    if (command == QuitCommand) {
        SingleInstance::sendToRunning(socketName(), command);
        return 0;
    }
    // Runs after everything below is gone: the new Clippie must find neither this one's
    // lock nor its shortcuts.
    bool updated = false;
    const auto startAgain = qScopeGuard([&updated, program = app.applicationFilePath()] {
        if (updated)
            QProcess::startDetached(program, {});
    });
    SingleInstance instance(socketName(), lockPath());
    if (!instance.becomeFirst(command))
        return 0;
    quitOnTerminationSignals(app);

    Settings settings(settingsPath(), defaultBarKey());
    Translator translator;
    translator.setLanguage(settings.language());
    app.installTranslator(&translator);
    Autostart autostart;
    if (autostart.available() && settings.takeFirstStart())
        autostart.setEnabled(true);

    HistoryStore store;
    const bool storeOpened = store.open(dataFolder() + QStringLiteral("/history.db"),
                                        [](bool mayCreate) { return historyKey(dataFolder(), mayCreate); });
    HistoryModel history(store);
    if (!storeOpened) {
        qWarning("history: %s", qPrintable(store.lastError()));
        history.setProblem(QT_TRANSLATE_NOOP("HistoryModel", "Your saved history could not be opened."));
    }
    BarController bar;
    ClipboardMonitor clipboard;
    const auto shortcutsOwner = desktopShortcuts();
    const auto pasterOwner = desktopPaster(clipboard);
    Shortcuts &shortcuts = *shortcutsOwner;
    TextPaster &paster = *pasterOwner;
    Theme theme;
#ifdef Q_OS_LINUX
    GnomeColors gnomeColors;
    QObject::connect(&gnomeColors, &GnomeColors::changed, &theme, &Theme::followGnome);
    if (GnomeShell::isDesktop())
        gnomeColors.follow();
#endif
    DeviceSync devices({.folder = dataFolder(),
                        .name = QSysInfo::machineHostName().section(u'.', 0, 0),
                        .kind = ThisComputer::kind()});
    Firewall firewall(DeviceFinder::DefaultPort);
    Updater updater({.currentVersion = app.applicationVersion(), .folder = dataFolder() + QStringLiteral("/update")});

    const auto applySettings = [&] {
        translator.setLanguage(settings.language());
        bar.setSide(settings.barSide());
        // While paused, only a drag with the keys held is a request to copy.
        shortcuts.setCopiesEveryDrag(settings.copyEveryDrag() && !clipboard.paused());
        // Other apps keep these keys until there is somebody to share with.
        shortcuts.setShareKeys(devices.friends()->count() > 0 ? settings.shareModifiers() : QStringList());
        shortcuts.setKeys(settings.modifiers(), settings.historyKey(), settings.barKey());
        // Letters go to the middle of the window, so then no app has to be asked.
        shortcuts.setAimsAtField(settings.animatePaste() && settings.pasteStyle() == Settings::Card);
        paster.setTypingAnimated(settings.animateTyping());
        devices.setBarSide(settings.barSide());
        // As Tokens.qml picks it.
        devices.setAccent(settings.accentColor().isEmpty() ? theme.accent().name().toUpper() : settings.accentColor());
        devices.setDiscoverable(settings.discoverable());
        history.setKeepsPrivate(settings.keepPrivate());
        clipboard.setReportsPrivate(settings.keepPrivate() || settings.sharePrivate());
        if (!settings.sharePrivate())
            devices.forgetPrivateCopy();
        if (!settings.shareFiles())
            devices.forgetFiles();
        devices.setTakesCopies(!clipboard.paused());
    };
#ifdef Q_OS_LINUX
    if (GnomeShell *shell = GnomeShell::instance()) {
        QObject::connect(&clipboard, &ClipboardMonitor::selectionVanished, shell, [&clipboard, shell] {
            clipboard.expectCopyByApp();
            shell->copySelection();
        });
        shell->setMayTurnOn(!settings.gnomeExtensionTurnedOn());
        QObject::connect(shell, &GnomeShell::turnedOn, &settings, &Settings::setGnomeExtensionTurnedOn);
    }
#endif
    applySettings();
    QObject::connect(&settings, &Settings::changed, &app, applySettings);
    QObject::connect(&theme, &Theme::changed, &app, applySettings);
    QObject::connect(&clipboard, &ClipboardMonitor::pausedChanged, &app, applySettings);
    QObject::connect(devices.friends(), &DeviceList::countChanged, &app, applySettings);

    bar.setClipCount(history.count());
    QObject::connect(&history, &HistoryModel::countChanged, &bar, [&] { bar.setClipCount(history.count()); });
    QObject::connect(&clipboard, &ClipboardMonitor::textCopied, &history, [&](const QString &text) { history.add(text); });
    QObject::connect(&clipboard, &ClipboardMonitor::textCopied, &devices, &DeviceSync::share);
    QObject::connect(&clipboard, &ClipboardMonitor::imageCopied, &history, [&](const ClipImage &image) { history.addImage(image); });
    QObject::connect(&clipboard, &ClipboardMonitor::filesCopied, &history, [&](const ClipFiles &files) { history.addFiles(files); });
    // First, or what is still arriving from another device would replace the new copy.
    QObject::connect(&clipboard, &ClipboardMonitor::privateTextCopied, &devices, &DeviceSync::copiedHere);
    QObject::connect(&clipboard, &ClipboardMonitor::imageCopied, &devices, [&](const ClipImage &image) {
        devices.copiedHere();
        devices.shareImage(image.png);
    });
    QObject::connect(&clipboard, &ClipboardMonitor::filesCopied, &devices, [&](const ClipFiles &files) {
        devices.copiedHere();
        if (settings.shareFiles())
            devices.shareFiles(files);
    });
    QObject::connect(&devices, &DeviceSync::filesNotSent, &history, [&](LargeCopySender::Problem problem) {
        history.setProblem(problem == LargeCopySender::NotAllowed
                               ? QT_TRANSLATE_NOOP("HistoryModel", "Your last files were not sent to your devices. Together they can be at most 100 MB, without folders.")
                               : QT_TRANSLATE_NOOP("HistoryModel", "Your last files did not reach all your devices."));
    });
    QObject::connect(&devices, &DeviceSync::friendMissedCopy, &history, [&](LargeCopySender::Problem problem) {
        history.setProblem(problem == LargeCopySender::NotAllowed
                               ? QT_TRANSLATE_NOOP("HistoryModel", "Your copy was not shared. Files can be at most 100 MB together, without folders.")
                               : QT_TRANSLATE_NOOP("HistoryModel", "What you last shared did not arrive."));
    });
    QObject::connect(&clipboard, &ClipboardMonitor::imageRefused, &history, [&] {
        history.setProblem(QT_TRANSLATE_NOOP("HistoryModel", "Your last image was not saved. It is too large or damaged."));
    });
    const auto originOf = [](bool fromFriend) { return fromFriend ? CopyOrigin::Friend : CopyOrigin::Own; };
    QObject::connect(&devices, &DeviceSync::copyReceived, &history,
                     [&](const QString &text, bool late, DeviceKind::Kind, Qt::Edge, const QString &, const QString &friendName) {
        if (clipboard.paused())
            return;
        history.add(text, originOf(!friendName.isEmpty()));
        // A late copy must not replace what the user copied since.
        if (!late)
            clipboard.setTextWithoutSaving(text);
    });
    QObject::connect(&devices, &DeviceSync::imageReceived, &history, [&](const ClipImage &image, bool late, bool fromFriend) {
        if (clipboard.paused())
            return;
        history.addImage(image, originOf(fromFriend));
        if (!late)
            clipboard.setImage(image.png);
    });
    QObject::connect(&devices, &DeviceSync::filesReceived, &history, [&](const ClipFiles &files, bool late, bool fromFriend) {
        if (clipboard.paused())
            return;
        history.addFiles(files, originOf(fromFriend));
        if (!late)
            clipboard.setFiles(files);
    });
    QObject::connect(&history, &HistoryModel::cleared, &devices, &DeviceSync::removeReceivedFiles);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &history, &HistoryModel::finishClearNow);
    QObject::connect(&clipboard, &ClipboardMonitor::privateTextCopied, &history, &HistoryModel::addPrivate);
    QObject::connect(&clipboard, &ClipboardMonitor::privateTextCopied, &devices, [&](const QString &text) {
        // Keeping them here is no permission to send them.
        if (settings.sharePrivate())
            devices.sharePrivate(text);
    });
    QObject::connect(&devices, &DeviceSync::privateCopyReceived, &clipboard, [&](const QString &text) {
        if (!clipboard.paused())
            clipboard.setPrivateText(text);
    });
    QObject::connect(&history, &HistoryModel::canUndoClearChanged, &devices, [&] {
        if (history.canUndoClear())
            devices.forgetWaitingCopies();
    });
    const auto showQuestions = [&] {
        bar.setQuestionWaiting(!devices.requestName().isEmpty() || firewall.asking() || updater.asking());
    };
    QObject::connect(&devices, &DeviceSync::pairingChanged, &bar, showQuestions);
    QObject::connect(&firewall, &Firewall::changed, &bar, showQuestions);
    QObject::connect(&updater, &Updater::changed, &bar, showQuestions);
    QObject::connect(&updater, &Updater::installed, &app, [&] {
        updated = true;
        app.quit();
    });
    QObject::connect(&firewall, &Firewall::answered, &settings, &Settings::setFirewallAnswered);
    QObject::connect(&firewall, &Firewall::opened, &devices, &DeviceSync::search);
    if (!settings.firewallAnswered())
        firewall.ask();
    QObject::connect(&shortcuts, &Shortcuts::barRequested, &bar, &BarController::toggleButtons);
    QObject::connect(&shortcuts, &Shortcuts::historyRequested, &bar, &BarController::toggleHistory);
    SharePicker sharePicker(history, devices);
    QObject::connect(&shortcuts, &Shortcuts::shareRequested, &sharePicker, [&](int index) {
        // The keys stay down between the number of the copy and that of the device.
        if (bar.mode() == BarController::Share && sharePicker.sentTo() < 0)
            sharePicker.sendTo(index);
        else if (sharePicker.start(index))
            bar.openShare();
    });
    QObject::connect(&sharePicker, &SharePicker::finished, &bar, [&] {
        if (bar.mode() == BarController::Share)
            bar.close();
    });
    // Images and files. False when it is a text.
    const auto pasteOtherAfter = [&paster, &history](int delay, int index) {
        if (const QByteArray image = history.imageAt(index); !image.isEmpty())
            QTimer::singleShot(delay, &paster, [&paster, image] { paster.pasteImage(image); });
        else if (const auto files = history.filesAt(index))
            QTimer::singleShot(delay, &paster, [&paster, files] { paster.pasteFiles(*files); });
        else
            return false;
        return true;
    };
    const auto pasteAfter = [&paster](int delay, const QString &text, bool isPrivate) {
        QTimer::singleShot(delay, &paster, [&paster, text, isPrivate] {
            if (isPrivate)
                paster.pastePrivate(text);
            else
                paster.paste(text);
        });
    };
    QObject::connect(&bar, &BarController::chosen, &clipboard, [&](int index) {
        if (pasteOtherAfter(FocusReturnMs, index)) {
            // Like a text. Files are not sent again: they are large, or came from there.
            devices.copiedHere();
            if (const QByteArray image = history.imageAt(index); !image.isEmpty())
                devices.shareImage(image);
            history.moveToFront(index);
            return;
        }
        const QString text = history.textAt(index);
        const bool isPrivate = history.isPrivateAt(index);
        if (text.isEmpty())
            return;
        // Either way it moves to the front.
        if (isPrivate)
            history.addPrivate(text);
        else
            clipboard.setText(text);
        pasteAfter(FocusReturnMs, text, isPrivate);
    });
    QObject::connect(&shortcuts, &Shortcuts::pasteRequested, &paster, [&](int index) {
        const int delay = bar.browsing() || bar.mode() == BarController::Share ? FocusReturnMs : 0;
        bar.close();
        if (!pasteOtherAfter(delay, index))
            pasteAfter(delay, history.textAt(index), history.isPrivateAt(index));
    });
    QObject::connect(&bar, &BarController::modeChanged, &shortcuts, [&] {
        shortcuts.setCaughtArrows(bar.mode() == BarController::Buttons ? bar.usedArrows() : Qt::Edges());
#ifdef Q_OS_LINUX
        if (GnomeShell *shell = GnomeShell::instance())
            shell->setCatchesDigits(bar.mode() == BarController::Share);
#endif
    });
    QObject::connect(&shortcuts, &Shortcuts::leftPressed, &bar, &BarController::moveLeft);
    QObject::connect(&shortcuts, &Shortcuts::rightPressed, &bar, &BarController::moveRight);
    QObject::connect(&shortcuts, &Shortcuts::upPressed, &bar, &BarController::moveUp);
    QObject::connect(&shortcuts, &Shortcuts::downPressed, &bar, &BarController::moveDown);
    QObject::connect(&shortcuts, &Shortcuts::dragStarted, &clipboard, &ClipboardMonitor::beginSelection);
    QObject::connect(&shortcuts, &Shortcuts::dragFinished, &clipboard, &ClipboardMonitor::finishSelection);
    QObject::connect(&instance, &SingleInstance::commandReceived, &app, [&](const QByteArray &received) {
        if (received == QuitCommand)
            app.quit();
        else if (received == HistoryCommand)
            bar.toggleHistory();
        else if (received == SettingsCommand)
            bar.openSettings();
    });

    QQmlApplicationEngine engine;
    engine.addImageProvider(QLatin1StringView(ImagePreviews::Name), new ImagePreviews(store)); // The engine owns it.
    engine.setInitialProperties({
        {"history", QVariant::fromValue(&history)},
        {"controller", QVariant::fromValue(&bar)},
        {"clipboard", QVariant::fromValue(&clipboard)},
        {"shortcuts", QVariant::fromValue(&shortcuts)},
        {"paster", QVariant::fromValue(&paster)},
        {"theme", QVariant::fromValue(&theme)},
        {"settings", QVariant::fromValue(&settings)},
        {"autostart", QVariant::fromValue(&autostart)},
        {"devices", QVariant::fromValue(&devices)},
        {"sharePicker", QVariant::fromValue(&sharePicker)},
        {"firewall", QVariant::fromValue(&firewall)},
        {"updater", QVariant::fromValue(&updater)},
    });
    QObject::connect(&translator, &Translator::changed, &engine, [&] {
        engine.retranslate();
        emit history.problemChanged();
        emit shortcuts.problemChanged();
        emit paster.problemChanged();
        emit devices.problemChanged();
    });
    engine.loadFromModule("Clippie", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    if (command == SettingsCommand)
        bar.openSettings();
    if (Updater::canInstall(app.applicationFilePath(), app.applicationVersion()))
        updater.check();
    return app.exec();
}
