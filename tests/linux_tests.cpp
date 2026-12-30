#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <xkbcommon/xkbcommon.h>

#include "fake_wayland.h"
#include "fake_x11.h"
#include "pictures.h"
#include "wayland_clipboard.h"
#include "x11_clipboard.h"
#include "autostart.h"
#include "clipboard_monitor.h"
#include "fake_github.h"
#include "firewall.h"
#include "hyprland_keys.h"
#include "gnome_paster.h"
#include "gnome_shell.h"
#include "hyprland_paster.h"
#include "hyprland_shortcuts.h"
#include "updater.h"

// What Clippie does on a Linux desktop, with stand-ins for Hyprland's tools.
// The arrow keys of a bar at the top.
static constexpr auto AtTheTop = Qt::Edges(Qt::LeftEdge | Qt::RightEdge | Qt::BottomEdge);

// Reads each new copy as the monitor does, and keeps what was found.
struct Reading {
    std::unique_ptr<WaylandClipboard> clipboard = WaylandClipboard::connect();
    QList<FoundCopy> found;
    QElapsedTimer sinceStart;

    Reading() {
        sinceStart.start();
        QObject::connect(clipboard.get(), &ClipboardReader::changed, clipboard.get(),
                         [this](QClipboard::Mode mode) { clipboard->read(mode, {.privateText = false, .image = true, .files = true}); });
        QObject::connect(clipboard.get(), &ClipboardReader::found, clipboard.get(),
                         [this](QClipboard::Mode, const FoundCopy &copy) { found << copy; });
    }
};

class LinuxTests : public QObject {
    Q_OBJECT

private:
    // A stand-in hyprctl that logs its arguments and prints `binds`.
    static QString fakeHyprctl(const QTemporaryDir &directory, const QByteArray &binds) {
        const QString path = directory.filePath("hyprctl");
        QFile script(path);
        if (!script.open(QIODevice::WriteOnly))
            return {};
        script.write("#!/bin/sh\necho \"$@\" >> '" + directory.filePath("log").toUtf8() + "'\n"
                     "[ \"$1\" = -j ] && echo '" + binds + "'\nexit 0\n");
        script.close();
        script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return path;
    }

    static QByteArray logOf(const QTemporaryDir &directory) {
        QFile log(directory.filePath("log"));
        return log.open(QIODevice::ReadOnly) ? log.readAll() : QByteArray();
    }

    static void write(const QString &path, const QByteArray &content) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(content) == content.size());
    }

    static QString writeScript(const QString &path, const QByteArray &commands) {
        write(path, "#!/bin/sh\n" + commands);
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return path;
    }

    static QByteArray keymapOf(const char *layout, const char *variant = "") {
        xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        const xkb_rule_names names{.rules = "evdev", .model = "pc105", .layout = layout, .variant = variant, .options = ""};
        xkb_keymap *keymap = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
        char *text = xkb_keymap_get_as_string(keymap, XKB_KEYMAP_FORMAT_TEXT_V1);
        const QByteArray result(text);
        free(text);
        xkb_keymap_unref(keymap);
        xkb_context_unref(context);
        return result;
    }

    // Answers commands as Hyprland does, and keeps which keys they pressed.
    class FakeHyprland : public QLocalServer {
    public:
        explicit FakeHyprland(const QTemporaryDir &directory) {
            listen(directory.filePath("commands"));
            connect(this, &QLocalServer::newConnection, this, [this] {
                QLocalSocket *client = nextPendingConnection();
                connect(client, &QLocalSocket::readyRead, client, [this, client] {
                    static const QRegularExpression key("mods = \"([^\"]*)\", key = \"code:(\\d+)\"");
                    const QString command = QString::fromUtf8(client->readAll());
                    const auto match = key.match(command);
                    client->write(command.startsWith("/eval ") && command.contains(window) ? "ok" : "error: another window");
                    if (command.contains(window))
                        strokes << HyprlandKeys::Stroke{match.captured(2).toInt(), match.captured(1).toUtf8()};
                    client->disconnectFromServer();
                    if (strokes.size() == leavesAfter)
                        window = "\"0x2\"";
                });
            });
        }
        HyprlandPaster::Session session(const QTemporaryDir &directory, const QByteArray &keymap) const {
            return {fakeHyprctl(directory, R"({"address":"0x1","class":"firefox"})"), fullServerName(), [keymap] { return keymap; }};
        }

        QList<HyprlandKeys::Stroke> strokes;
        QString window = "\"0x1\"";
        qsizetype leavesAfter = -1; // The user goes to another window then.
    };

private slots:
    void readsFirewallRules() {
        const auto allows = [](const char *rules) { return Firewall::allows(rules, 47653); };
        QVERIFY(allows("### tuple ### allow any 47653 0.0.0.0/0 any 0.0.0.0/0 in comment=636c6970706965\n"));
        QVERIFY(allows("### tuple ### allow any any 0.0.0.0/0 any 192.168.1.0/24 in_wlan0\n"));
        QVERIFY(allows("### tuple ### allow tcp 47653 0.0.0.0/0 any 0.0.0.0/0 in\n"
                       "### tuple ### allow udp 47653 0.0.0.0/0 any 0.0.0.0/0 in\n"));
        QVERIFY(!allows("### tuple ### allow tcp 47653 0.0.0.0/0 any 0.0.0.0/0 in\n"));
        QVERIFY(!allows("### tuple ### deny any 47653 0.0.0.0/0 any 0.0.0.0/0 in\n"));
        QVERIFY(!allows("### tuple ### allow any 47653 0.0.0.0/0 any 0.0.0.0/0 out\n"));
        QVERIFY(!allows("### tuple ### allow udp 53317 0.0.0.0/0 any 0.0.0.0/0 in\n"));
        QVERIFY(!allows("*filter\n"));
    }

    void installsAnUpdateWithPacman() {
        QTemporaryDir directory;
        QVERIFY(QDir(directory.path()).mkpath("packages/clippie-1.0.0-1"));
        QVERIFY(QDir(directory.path()).mkpath("packages/qt6-base-6.12.1-1"));
        const QByteArray log = "'" + directory.filePath("log").toUtf8() + "'";
        // A stand-in pacman that would install these packages, and logs the file it gets to install.
        const auto plan = [&](const QByteArray &names, int code = 0) {
            const QString path = directory.filePath("pacman-" + QString::fromLatin1(names).replace(u' ', u'_') + QString::number(code));
            return writeScript(path, "if [ \"$2\" = --noconfirm ]; then echo \"$1 $3\" >> " + log + "; cat \"$3\" >> " + log
                                         + "; exit; fi\nprintf '%s\\n' " + names + "\nexit " + QByteArray::number(code) + "\n");
        };
        FakeGitHub github("v2.0.0", "clippie-2.0.0-1-x86_64.pkg.tar.zst", "the package");
        const Updater::Options options{.currentVersion = "1.0.0", .folder = directory.filePath("update"),
                                       .latestRelease = github.url("/latest"), .elevate = writeScript(directory.filePath("elevate"), "exec \"$@\"\n"),
                                       .debian = false,
                                       .pacman = plan("clippie"), .packages = directory.filePath("packages")};
        Updater updater(options);
        QSignalSpy installed(&updater, &Updater::installed);
        updater.check();
        QTRY_COMPARE(updater.state(), Updater::Available);
        QCOMPARE(updater.version(), QStringLiteral("2.0.0"));
        QCOMPARE(logOf(directory), QByteArray()); // Nothing happens before the yes.
        QVERIFY(!QFile::exists(options.folder));
        updater.accept();
        QTRY_COMPARE(installed.count(), 1);
        QVERIFY(!updater.asking());
        const QList<QByteArray> lines = logOf(directory).split('\n');
        QCOMPARE(lines.size(), 2);
        QVERIFY(lines.at(0).startsWith("-U /") && lines.at(0).endsWith("-x86_64.pkg.tar.zst"));
        QVERIFY(!lines.at(0).contains(directory.path().toUtf8())); // A copy the user cannot reach.
        QCOMPARE(lines.at(1), QByteArray("the package"));
        QVERIFY(!QFile::exists(QFileInfo(QString::fromUtf8(lines.at(0).sliced(3))).path())); // Cleaned up.

        // Another program changes the download while the password is asked.
        QFile::remove(directory.filePath("log"));
        auto swapping = options;
        swapping.elevate = writeScript(directory.filePath("swap"), "echo changed > \"$5\"\nexec \"$@\"\n");
        Updater swapped(swapping);
        QSignalSpy wrong(&swapped, &Updater::installed);
        swapped.check();
        QTRY_COMPARE(swapped.state(), Updater::Available);
        swapped.accept();
        QTRY_COMPARE(swapped.state(), Updater::Failed);
        QCOMPARE(wrong.count(), 0);
        QCOMPARE(logOf(directory), QByteArray());

        auto refusing = options;
        refusing.elevate = "false";
        Updater refused(refusing);
        QSignalSpy never(&refused, &Updater::installed);
        refused.check();
        QTRY_COMPARE(refused.state(), Updater::Available);
        refused.accept();
        QTRY_COMPARE(refused.state(), Updater::Failed);
        QCOMPARE(never.count(), 0);

        // Whatever else is installed stays as it is; something new may come along.
        const auto outcomeOf = [&](const QString &pacman) {
            auto changed = options;
            changed.pacman = pacman;
            Updater planned(changed);
            planned.check();
            const auto settled = [&] { return planned.state() == Updater::SystemTooOld || planned.state() == Updater::Idle; };
            if (!QTest::qWaitFor([&] { return planned.state() == Updater::Available; }))
                return Updater::Failed;
            planned.accept();
            return QTest::qWaitFor(settled) ? planned.state() : Updater::Failed;
        };
        QFile::remove(directory.filePath("log"));
        QCOMPARE(outcomeOf(plan("qt6-base clippie")), Updater::SystemTooOld);
        QCOMPARE(outcomeOf(plan("", 1)), Updater::SystemTooOld); // Not to be had at all.
        QCOMPARE(logOf(directory), QByteArray()); // So nobody is asked for a password.
        QCOMPARE(outcomeOf(plan("qt6 clippie")), Updater::Idle);
        QVERIFY(!logOf(directory).isEmpty());
    }

    void installsAnUpdateWithApt() {
        QTemporaryDir directory;
        const QByteArray log = "'" + directory.filePath("log").toUtf8() + "'";
        // A stand-in apt-get that would do this, and logs what it gets to install.
        const auto outcomeOf = [&](const QByteArray &plan) {
            QFile::remove(directory.filePath("log"));
            FakeGitHub github("v2.0.0", "clippie_2.0.0_amd64.deb", "the package");
            Updater updater({.currentVersion = "1.0.0", .folder = directory.filePath("update"), .latestRelease = github.url("/latest"),
                             .elevate = writeScript(directory.filePath("elevate"), "exec \"$@\"\n"), .debian = true,
                             .aptGet = writeScript(directory.filePath("apt-get"),
                                                   "if [ \"$1\" = --simulate ]; then echo '" + plan + "'; exit; fi\n"
                                                   "echo \"$@\" >> " + log + "; for file; do :; done; cat \"$file\" >> " + log + "\n")});
            updater.check();
            if (!QTest::qWaitFor([&] { return updater.state() == Updater::Available; }))
                return Updater::Failed;
            updater.accept();
            const auto settled = [&] { return updater.state() == Updater::SystemTooOld || updater.state() == Updater::Idle; };
            return QTest::qWaitFor(settled) ? updater.state() : Updater::Failed;
        };
        QCOMPARE(outcomeOf("Inst libnew (1.0 Ubuntu)\nInst clippie [1.0.0] (2.0.0 local)\nConf clippie"), Updater::Idle);
        const QByteArray installed = logOf(directory);
        QVERIFY(installed.startsWith("install --yes --no-remove "));
        QVERIFY(installed.contains("_amd64.deb\nthe package"));
        QVERIFY(!installed.contains(directory.path().toUtf8())); // A copy the user cannot reach.
        QCOMPARE(outcomeOf("Inst libqt6core6t64 [6.10] (6.11 Ubuntu)\nInst clippie [1.0.0] (2.0.0 local)"), Updater::SystemTooOld);
        QCOMPARE(outcomeOf("Remv clippie-friend [1.0]\nInst clippie [1.0.0] (2.0.0 local)"), Updater::SystemTooOld);
        QCOMPARE(logOf(directory), QByteArray()); // So nobody is asked for a password.
    }

    void turnsOnTheGnomeExtension() {
        const QString ours = "'clippie@thermedwolf.github.io'";
        QCOMPARE(GnomeShell::withExtension("@as []"), '[' + ours + ']');
        QCOMPARE(GnomeShell::withExtension("['a@b', 'c@d']"), "['a@b', 'c@d', " + ours + ']');
        QCOMPARE(GnomeShell::withExtension("['a@b', " + ours + ']'), "['a@b', " + ours + ']');
        QCOMPARE(GnomeShell::withExtension(""), QString()); // Something is wrong: change nothing.
    }

    void choosesHowToPasteOnGnome() {
        using Method = GnomePaster::Method;
        const auto method = [](const QString &text, const QString &app, bool takesText = true) { return GnomePaster::methodFor(text, app, takesText); };
        QCOMPARE(method("hello", ""), Method::None);
        QCOMPARE(method("hello", "org.gnome.TextEditor"), Method::Type);
        QCOMPARE(method("hello", "XWaylandApp", false), Method::Paste);
        QCOMPARE(method("two\nlines", "org.gnome.TextEditor"), Method::Paste);
        QCOMPARE(method("ls", "org.gnome.Ptyxis"), Method::PasteInTerminal);
        QCOMPARE(method("ls", "gnome-terminal-server"), Method::PasteInTerminal);
    }

    void opensTheFirewallOnlyWhenNeeded() {
        QTemporaryDir directory;
        const QByteArray log = "'" + directory.filePath("log").toUtf8() + "'";
        const QString ufw = writeScript(directory.filePath("ufw"), "echo \"$@\" >> " + log + "\n");
        // Runs the script it is given, but with that stand-in for ufw.
        const QString elevate = writeScript(directory.filePath("elevate"), "exec \"$1\" \"$2\" \"$3\" \"$4\" '" + ufw.toUtf8() + "' \"$6\"\n");
        Firewall firewall(47653, directory.path(), elevate);
        QSignalSpy opened(&firewall, &Firewall::opened), answered(&firewall, &Firewall::answered);
        firewall.ask(); // No ufw here.
        QVERIFY(!firewall.asking() && !firewall.blocks());
        write(directory.filePath("ufw.conf"), "# comment\nENABLED=no\n");
        firewall.ask();
        QVERIFY(!firewall.asking());
        write(directory.filePath("ufw.conf"), "ENABLED=yes\nLOGLEVEL=low\n");
        write(directory.filePath("user.rules"), "### tuple ### allow any 47653 0.0.0.0/0 any 0.0.0.0/0 in\n");
        firewall.ask();
        QVERIFY(!firewall.asking());
        write(directory.filePath("user.rules"), "*filter\n");
        firewall.ask();
        QVERIFY(firewall.asking() && firewall.blocks());
        QCOMPARE(logOf(directory), QByteArray()); // Nothing happens before the yes.
        firewall.allow();
        QVERIFY(firewall.working());
        QTRY_COMPARE(opened.count(), 1);
        QCOMPARE(answered.count(), 1);
        QVERIFY(!firewall.asking() && !firewall.blocks() && !firewall.failed() && !firewall.working());
        QCOMPARE(logOf(directory), QByteArray("allow from 10.0.0.0/8 to any port 47653 comment clippie\n"
                                              "allow from 172.16.0.0/12 to any port 47653 comment clippie\n"
                                              "allow from 192.168.0.0/16 to any port 47653 comment clippie\n"
                                              "allow from 169.254.0.0/16 to any port 47653 comment clippie\n"));

        Firewall refused(47653, directory.path(), "false");
        refused.ask();
        refused.allow();
        QTRY_VERIFY(refused.failed());
        QVERIFY(refused.asking() && refused.blocks());
        Firewall missing(47653, directory.path(), directory.filePath("nothing"));
        missing.allow();
        QTRY_VERIFY(missing.failed());
    }

    void findsKeysUsedByOthers() {
        const auto taken = [](const QByteArray &binds, const QStringList &modifiers = {"CTRL", "ALT"}) {
            return HyprlandShortcuts::takenKeys(binds, modifiers, {"V", "Down"});
        };
        QCOMPARE(taken("not json"), QStringList());
        QCOMPARE(taken(R"([{"modmask":68,"key":"V","description":"Other"}])"), QStringList());
        QCOMPARE(taken(R"([{"modmask":68,"key":"V","description":"Other"}])", {"SUPER", "CTRL"}), QStringList("V"));
        QCOMPARE(taken(R"([{"modmask":12,"key":"DELETE","description":"Other"}])"), QStringList());
        QCOMPARE(taken(R"([{"modmask":12,"key":"V","submap":"resize","description":"Other"}])"), QStringList());
        QCOMPARE(taken(R"([{"modmask":12,"key":"V","description":"Clippie: clipboard history"}])"), QStringList());
        QCOMPARE(taken(R"([{"modmask":0,"key":"LEFT"},{"modmask":0,"key":"","keycode":116},{"modmask":12,"key":"right"}])"),
                 QStringList({"plain Left", "plain Down"}));
        QCOMPARE(taken(R"([{"modmask":12,"key":"DOWN"},{"modmask":0,"key":"Down"}])"), QStringList({"Down", "plain Down"}));
        QCOMPARE(taken(R"([{"modmask":12,"key":"v"},{"modmask":12,"key":"","keycode":12},{"modmask":12,"key":"mouse:272"}])"),
                 QStringList({"V", "3", "mouse:272"}));
        const QByteArray withShift = R"([{"modmask":13,"key":"","keycode":12},{"modmask":13,"key":"V"},{"modmask":12,"key":"4"}])";
        QCOMPARE(taken(withShift), QStringList("4"));
        QCOMPARE(HyprlandShortcuts::takenKeys(withShift, {"CTRL", "ALT"}, {"V"}, {"CTRL", "ALT", "SHIFT"}), QStringList({"share 3", "4"}));
    }

    void addsShortcutsOnConnectReloadAndChange() {
        QTemporaryDir directory;
        QLocalServer hyprland;
        QVERIFY(hyprland.listen(directory.filePath("events")));
        HyprlandShortcuts shortcuts(fakeHyprctl(directory, R"([{"modmask":12,"key":"3","description":"Mine"}])"),
                                    hyprland.fullServerName());
        shortcuts.setKeys({"CTRL", "ALT"}, "V", "Down");
        QTRY_VERIFY(logOf(directory).contains(
            R"(clippie.start({ modifiers = { "CTRL", "ALT" }, share = {}, history = { name = "V", key = "V" }, bar = { name = "Down", key = "code:116" }, taken = { ["3"] = true, }, every_drag = false, terminals = { "foot", )"));
        QTRY_VERIFY(shortcuts.problem().contains("Ctrl+Alt+3"));

        QVERIFY(hyprland.hasPendingConnections() || hyprland.waitForNewConnection(1000));
        QLocalSocket *events = hyprland.nextPendingConnection();
        const auto before = logOf(directory).count("clippie.start({");
        events->write("configreloaded>>\n");
        events->flush();
        QTRY_COMPARE(logOf(directory).count("clippie.start({"), before + 1);

        // Changes made faster than Hyprland answers still end on the last one.
        shortcuts.setKeys({"SUPER", "ALT"}, "V", "Down");
        shortcuts.setKeys({"SUPER", "ALT"}, "B", "Down");
        const auto lastStart = [&] {
            const QByteArray log = logOf(directory);
            return log.mid(log.lastIndexOf("clippie.start({ "));
        };
        QTRY_VERIFY(lastStart().contains(R"(modifiers = { "SUPER", "ALT" }, share = {}, history = { name = "B", key = "B" }, bar = { name = "Down", key = "code:116" }, taken = { }, every_drag = false)"));
        shortcuts.setCopiesEveryDrag(true);
        QTRY_VERIFY(lastStart().contains(R"(taken = { }, every_drag = true)"));
        QTRY_COMPARE(shortcuts.problem(), QString());
    }

    void sharesOnlyWithSomebodyToShareWith() {
        QTemporaryDir directory;
        QLocalServer hyprland;
        QVERIFY(hyprland.listen(directory.filePath("events")));
        HyprlandShortcuts shortcuts(fakeHyprctl(directory, R"([{"modmask":13,"key":"3","description":"Mine"}])"),
                                    hyprland.fullServerName());
        QSignalSpy shared(&shortcuts, &Shortcuts::shareRequested);
        shortcuts.setKeys({"CTRL", "ALT"}, "V", "Down");
        QTRY_VERIFY(logOf(directory).contains("share = {}"));
        QCOMPARE(shortcuts.problem(), QString());
        shortcuts.setShareKeys({"CTRL", "ALT", "SHIFT"});
        QTRY_VERIFY(logOf(directory).contains(R"(share = {"CTRL", "ALT", "SHIFT"})"));
        QVERIFY(logOf(directory).contains(R"(taken = { ["share 3"] = true, })"));
        QTRY_VERIFY2(shortcuts.problem().contains("Ctrl+Alt+Shift+3"), qPrintable(shortcuts.problem()));
        QVERIFY(shortcuts.isTaken("share 3") && !shortcuts.isTaken("3"));

        QVERIFY(hyprland.hasPendingConnections() || hyprland.waitForNewConnection(1000));
        QLocalSocket *events = hyprland.nextPendingConnection();
        events->write("custom>>clippie:share 0\ncustom>>clippie:share\ncustom>>clippie:share 10\ncustom>>clippie:share 2\n");
        events->flush();
        QTRY_COMPARE(shared.count(), 1);
        QCOMPARE(shared.at(0).at(0).toInt(), 1);
    }

    void readsTheDigitOnAKeyByItsPlace() {
        HyprlandShortcuts shortcuts("/bin/false", "/nowhere");
        QCOMPARE(shortcuts.digit(Qt::Key_1, 10), 1);
        QCOMPARE(shortcuts.digit(Qt::Key_Exclam, 10), 1); // Shift is still down.
        QCOMPARE(shortcuts.digit(Qt::Key_9, 0), 9);
        QCOMPARE(shortcuts.digit(Qt::Key_5, 84), 5); // The one with the numbers apart.
        QCOMPARE(shortcuts.digit(Qt::Key_0, 19), 0);
        QCOMPARE(shortcuts.digit(Qt::Key_A, 38), 0);
        QCOMPARE(shortcuts.digit(Qt::Key_Return, 0), 0);
    }

    void catchesArrowsOnlyWhileAsked() {
        QTemporaryDir directory;
        QLocalServer hyprland;
        QVERIFY(hyprland.listen(directory.filePath("events")));
        HyprlandShortcuts shortcuts(fakeHyprctl(directory, R"([{"modmask":0,"key":"left","description":"Mine"}])"),
                                    hyprland.fullServerName());
        QSignalSpy left(&shortcuts, &Shortcuts::leftPressed), down(&shortcuts, &Shortcuts::downPressed), up(&shortcuts, &Shortcuts::upPressed);
        shortcuts.setKeys({"CTRL", "ALT"}, "V", "Down");
        shortcuts.setCaughtArrows(AtTheTop); // Before Hyprland has the script.
        const auto calls = [&](const char *state) { return logOf(directory).count(QByteArray("catch_arrows(") + state + ")"); };
        QTRY_COMPARE(calls("{ Left = true, Right = true, Down = true, }"), 1);
        QVERIFY(logOf(directory).contains(R"(["plain Left"] = true)"));
        QCOMPARE(shortcuts.problem(), QString());
        // The last wish wins, however fast the user moves.
        shortcuts.setCaughtArrows({});
        shortcuts.setCaughtArrows(AtTheTop);
        shortcuts.setCaughtArrows({});
        QTRY_VERIFY(logOf(directory).trimmed().endsWith("catch_arrows({ }) end"));

        QVERIFY(hyprland.hasPendingConnections() || hyprland.waitForNewConnection(1000));
        QLocalSocket *events = hyprland.nextPendingConnection();
        events->write("custom>>clippie:arrow Left\ncustom>>clippie:arrow Up\ncustom>>clippie:arrow Sideways\ncustom>>clippie:arrow Down\n");
        events->flush();
        QTRY_COMPARE(down.count(), 1);
        QCOMPARE(left.count(), 1);
        QCOMPARE(up.count(), 1);
        shortcuts.setCaughtArrows(Qt::LeftEdge | Qt::TopEdge | Qt::BottomEdge); // As with the bar on the right.
        QTRY_VERIFY(logOf(directory).trimmed().endsWith("catch_arrows({ Left = true, Up = true, Down = true, }) end"));
    }

    void givesTheArrowsBackAfterAFailedCall() {
        QTemporaryDir directory;
        QLocalServer hyprland;
        QVERIFY(hyprland.listen(directory.filePath("events")));
        const QString hyprctl = fakeHyprctl(directory, "[]");
        HyprlandShortcuts shortcuts(hyprctl, hyprland.fullServerName());
        shortcuts.setKeys({"CTRL", "ALT"}, "V", "Down");
        shortcuts.setCaughtArrows(AtTheTop);
        QTRY_VERIFY(logOf(directory).contains("catch_arrows({ Left = true"));
        QTest::qWait(100);
        QVERIFY(QFile::rename(hyprctl, hyprctl + ".away"));
        shortcuts.setCaughtArrows({});
        QTest::qWait(100);
        QVERIFY(QFile::rename(hyprctl + ".away", hyprctl));
        QTRY_VERIFY(logOf(directory).contains("catch_arrows({ })"));

        // Hyprland may have done what a failed call asked.
        const auto calls = logOf(directory).count("catch_arrows({ })");
        QVERIFY(QFile::rename(hyprctl, hyprctl + ".away"));
        shortcuts.setCaughtArrows(AtTheTop);
        QTest::qWait(100);
        shortcuts.setCaughtArrows({});
        QTest::qWait(100);
        QVERIFY(QFile::rename(hyprctl + ".away", hyprctl));
        QTRY_VERIFY(logOf(directory).count("catch_arrows({ })") > calls);
    }

    void reportsShortcutsAndDrags() {
        QTemporaryDir directory;
        QLocalServer hyprland;
        QVERIFY(hyprland.listen(directory.filePath("events")));
        HyprlandShortcuts shortcuts(fakeHyprctl(directory, "[]"), hyprland.fullServerName());
        QSignalSpy history(&shortcuts, &HyprlandShortcuts::historyRequested), bar(&shortcuts, &Shortcuts::barRequested);
        QSignalSpy started(&shortcuts, &HyprlandShortcuts::dragStarted);
        QSignalSpy finished(&shortcuts, &HyprlandShortcuts::dragFinished);
        QSignalSpy moved(&shortcuts, &Shortcuts::dragMoved), ended(&shortcuts, &Shortcuts::dragEnded);
        QVERIFY(hyprland.hasPendingConnections() || hyprland.waitForNewConnection(1000));
        QLocalSocket *events = hyprland.nextPendingConnection();
        events->write("workspace>>2\ncustom>>clippie:history\ncustom>>clippie:bar\ncustom>>other:history\n"
                      "custom>>clippie:drag-start\ncustom>>clippie:drag-cancel\n"
                      "custom>>clippie:drag-start\ncustom>>clippie:drag-move\ncustom>>clippie:drag-end 300 200 100 180\n");
        events->flush();
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(history.count(), 1);
        QCOMPARE(bar.count(), 1);
        QCOMPARE(started.count(), 2);
        QCOMPARE(moved.count(), 1);
        QCOMPARE(ended.count(), 2); // Also after a click.
        const QRect area = finished.at(0).at(0).toRect();
        QVERIFY(area.contains(200, 190));
        QVERIFY(area.width() >= 199 && area.height() >= 19);
    }

    void reportsHeldKeysAndPastes() {
        QTemporaryDir directory;
        QLocalServer hyprland;
        QVERIFY(hyprland.listen(directory.filePath("events")));
        HyprlandShortcuts shortcuts(fakeHyprctl(directory, "[]"), hyprland.fullServerName());
        QSignalSpy held(&shortcuts, &Shortcuts::keysHeld), released(&shortcuts, &Shortcuts::keysReleased);
        QSignalSpy pastes(&shortcuts, &Shortcuts::pasteRequested), sharing(&shortcuts, &Shortcuts::shareKeysHeld);
        QVERIFY(hyprland.hasPendingConnections() || hyprland.waitForNewConnection(1000));
        QLocalSocket *events = hyprland.nextPendingConnection();
        events->write("custom>>clippie:share-hold 1 2 30 40\ncustom>>clippie:share-hold\ncustom>>clippie:hold 10 -20 300 200\ncustom>>clippie:hold\ncustom>>clippie:paste 3 10 20 300 200\n"
                      "custom>>clippie:paste 0 10 20 300 200\ncustom>>clippie:paste 10 10 20 300 200\ncustom>>clippie:paste 3\ncustom>>clippie:release\n");
        events->flush();
        QTRY_COMPARE(released.count(), 1);
        QCOMPARE(held.count(), 1);
        QCOMPARE(held.at(0).at(0).toRect(), QRect(10, -20, 300, 200));
        QCOMPARE(pastes.count(), 1);
        QCOMPARE(pastes.at(0).at(0).toInt(), 2);
        QCOMPARE(pastes.at(0).at(1).toRect(), QRect(10, 20, 300, 200));
        QCOMPARE(sharing.count(), 1);
        QCOMPARE(sharing.at(0).at(0).toRect(), QRect(1, 2, 30, 40));
        events->write("configreloaded>>\n"); // The script is gone, so nobody else would tell.
        events->flush();
        QTRY_COMPARE(released.count(), 2);
    }

    void choosesHowToPaste() {
        using Method = HyprlandPaster::Method;
        const QByteArray editor = R"({"address":"0x1","class":"firefox","tags":[]})";
        const QByteArray tagged = R"({"address":"0x1","class":"x","tags":["terminal*"]})";
        const QByteArray named = R"({"address":"0x1","class":"com.mitchellh.ghostty"})";
        QCOMPARE(HyprlandPaster::methodFor("hi", "{}"), Method::None);
        QCOMPARE(HyprlandPaster::methodFor("hi", "Invalid"), Method::None);
        QCOMPARE(HyprlandPaster::methodFor("héllo 😀", editor), Method::Type);
        QCOMPARE(HyprlandPaster::methodFor("ls\n", editor), Method::Paste);
        QCOMPARE(HyprlandPaster::methodFor("a\tb", editor), Method::Paste);
        QCOMPARE(HyprlandPaster::methodFor(QString("a") + QChar::LineSeparator + "b", editor), Method::Paste);
        QCOMPARE(HyprlandPaster::methodFor(QString(TextPaster::MaxTypedLength + 1, 'x'), editor), Method::Paste);
        QCOMPARE(HyprlandPaster::methodFor("ls", tagged), Method::PasteInTerminal);
        QCOMPARE(HyprlandPaster::methodFor("ls", named), Method::PasteInTerminal);
    }

    void findsTheKeysOfEachLetter() {
        using Strokes = QList<HyprlandKeys::Stroke>;
        const QByteArray plain = keymapOf("us"), withDeadKeys = keymapOf("us", "intl");
        QCOMPARE(HyprlandKeys::strokesFor("aA 1!", plain), Strokes({{38, ""}, {38, "SHIFT"}, {65, ""}, {10, ""}, {10, "SHIFT"}}));
        // On this one, ' waits for the next letter. With AltGr it does not.
        QCOMPARE(HyprlandKeys::strokesFor("'\"\u00e9", withDeadKeys), Strokes({{48, "MOD5"}, {48, "SHIFT MOD5"}, {26, "MOD5"}}));
        QCOMPARE(HyprlandKeys::strokesFor("a", keymapOf("fr")), Strokes({{24, ""}}));
        QCOMPARE(HyprlandKeys::strokesFor("1", keymapOf("fr")), Strokes({{10, "SHIFT"}})); // Not on the keypad.
        for (const char *missing : {"caf\u00e9", "\U0001f600", "a\u0416"})
            QVERIFY(!HyprlandKeys::strokesFor(missing, plain));
        QVERIFY(!HyprlandKeys::strokesFor("a", {}) && !HyprlandKeys::strokesFor("a", "nonsense"));
    }

    void typesLetterByLetterInOrder() {
        QTemporaryDir directory;
        FakeHyprland hyprland(directory);
        const QByteArray keymap = keymapOf("us");
        ClipboardMonitor clipboard;
        HyprlandPaster paster(clipboard, hyprland.session(directory, keymap));
        paster.paste("One ");
        paster.paste("two");
        QVERIFY(paster.busy());
        QTRY_VERIFY(!paster.busy());
        QCOMPARE(hyprland.strokes, *HyprlandKeys::strokesFor("One two", keymap));
        QCOMPARE(paster.problem(), QString());
        QVERIFY(!logOf(directory).contains("send_key_state")); // Arguments are visible to other users.
    }

    void stopsTypingInAnotherWindow() {
        QTemporaryDir directory;
        FakeHyprland hyprland(directory);
        hyprland.leavesAfter = 2;
        ClipboardMonitor clipboard;
        HyprlandPaster paster(clipboard, hyprland.session(directory, keymapOf("us")));
        paster.paste("hello");
        QTRY_VERIFY(!paster.busy());
        QCOMPARE(hyprland.strokes.size(), 2);
        QVERIFY(!paster.problem().isEmpty());
        hyprland.close(); // No answer at all.
        paster.paste("hello");
        QTRY_VERIFY(!paster.busy());
        QVERIFY(!paster.problem().isEmpty());
    }

    void pastesWhatTheKeyboardCannotType() {
        QTemporaryDir directory;
        FakeHyprland hyprland(directory);
        ClipboardMonitor clipboard;
        HyprlandPaster paster(clipboard, hyprland.session(directory, keymapOf("us")));
        paster.paste("hi 😀");
        QTRY_VERIFY(!paster.busy());
        QCOMPARE(paster.problem(), QString());
        QVERIFY(hyprland.strokes.isEmpty() && logOf(directory).contains("send_key_state"));
        QVERIFY(logOf(directory).contains("window.address ~= \"0x1\"")); // Hyprland refuses it in another one.
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("hi 😀"));
    }

    void pastesShortTextAtOnceWithoutTheAnimation() {
        QTemporaryDir directory;
        ClipboardMonitor clipboard;
        FakeHyprland hyprland(directory);
        HyprlandPaster paster(clipboard, hyprland.session(directory, keymapOf("us")));
        paster.setTypingAnimated(false);
        paster.paste("short");
        QTRY_VERIFY(!paster.busy());
        QCOMPARE(paster.problem(), QString());
        QVERIFY(hyprland.strokes.isEmpty());
        QVERIFY(logOf(directory).contains("send_key_state"));
    }

    static bool isMarkedPrivate() {
        MimeDataSource source(QGuiApplication::clipboard()->mimeData());
        return CopyReader::read(source, {}).isPrivate;
    }

    void pastesAPasswordWithoutTypingIt() {
        QTemporaryDir directory;
        ClipboardMonitor clipboard(nullptr, 300);
        clipboard.setReportsPrivate(true);
        QSignalSpy copied(&clipboard, &ClipboardMonitor::textCopied);
        QSignalSpy secret(&clipboard, &ClipboardMonitor::privateTextCopied);
        FakeHyprland hyprland(directory);
        HyprlandPaster paster(clipboard, hyprland.session(directory, keymapOf("us")));
        paster.pastePrivate("hunter2");
        QTRY_VERIFY(!paster.busy());
        QCOMPARE(paster.problem(), QString());
        QVERIFY(hyprland.strokes.isEmpty());
        QVERIFY(logOf(directory).contains("send_key_state") && !logOf(directory).contains("hunter2"));
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("hunter2"));
        QVERIFY(isMarkedPrivate());
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), QString());
        QCOMPARE(copied.count() + secret.count(), 0);

        paster.paste("short"); // The next one is typed again.
        QTRY_VERIFY(!paster.busy());
        QCOMPARE(hyprland.strokes.size(), 5);
    }

    void autostartWritesAndRemovesItsEntry() {
        QTemporaryDir directory;
        const QString folder = directory.filePath("new/autostart");
        Autostart autostart(folder, "/opt/my apps/50% \"off\"/clippie");
        QVERIFY(autostart.available() && !autostart.enabled());
        autostart.setEnabled(true);
        QVERIFY(autostart.enabled() && !autostart.failed());
        QFile entry(folder + "/clippie.desktop");
        QVERIFY(entry.open(QIODevice::ReadOnly));
        QVERIFY(entry.readAll().contains(R"(Exec="/opt/my apps/50%% \\"off\\"/clippie")"));
        autostart.setEnabled(false);
        QVERIFY(!autostart.enabled() && !autostart.failed());

        Autostart blocked("/proc/clippie", "/usr/bin/clippie");
        blocked.setEnabled(true);
        QVERIFY(blocked.failed() && !blocked.enabled());
    }

    void pastesLongTextWithoutSavingItAgain() {
        QTemporaryDir directory;
        ClipboardMonitor clipboard;
        QSignalSpy copied(&clipboard, &ClipboardMonitor::textCopied);
        HyprlandPaster paster(clipboard, {fakeHyprctl(directory, R"({"address":"0x1","class":"foot"})"), {}, {}});
        paster.paste("line one\nline two");
        QTRY_VERIFY(!paster.busy());
        QVERIFY(logOf(directory).contains("CTRL SHIFT"));
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("line one\nline two"));
        QCOMPARE(copied.count(), 0);
        QGuiApplication::clipboard()->setText("copied by the user");
        QTRY_COMPARE(copied.count(), 1);
    }

    // Clipboard keepers, such as that of Omarchy, put a text back as if it were copied again.
    // Sharing it then would send it around between the devices without end.
    void aPlacedTextIsNotNewWhenReportedAgain() {
        constexpr int PlacedTextMs = 300;
        ClipboardMonitor clipboard(nullptr, ClipboardMonitor::PrivateTextMs, PlacedTextMs);
        QSignalSpy copied(&clipboard, &ClipboardMonitor::textCopied);
        const auto copyElsewhere = [](const QString &text) { QGuiApplication::clipboard()->setText(text); };
        clipboard.setTextWithoutSaving("first");
        clipboard.setTextWithoutSaving("second");
        for (const char *text : {"second", "first", "second"}) {
            QGuiApplication::clipboard()->clear();
            copyElsewhere(text);
        }
        QTest::qWait(50);
        QCOMPARE(copied.count(), 0);

        clipboard.setText("second"); // Chosen in the history.
        QTRY_COMPARE(copied.count(), 1);
        copyElsewhere("something else");
        QTRY_COMPARE(copied.count(), 2);

        clipboard.setTextWithoutSaving("third");
        QTest::qWait(PlacedTextMs + 100);
        copyElsewhere("third"); // By the user, who may want it on the other devices.
        QTRY_COMPARE(copied.count(), 3);
    }

    void aPlacedTextIsNotNewWhileADraggedCopyIsAwaited() {
        ClipboardMonitor clipboard;
        QSignalSpy copied(&clipboard, &ClipboardMonitor::textCopied);
        QSignalSpy dragged(&clipboard, &ClipboardMonitor::selectionCopied);
        clipboard.expectCopyByApp();
        clipboard.setTextWithoutSaving("received");
        QGuiApplication::clipboard()->clear();
        QGuiApplication::clipboard()->setText("received"); // Put back by a clipboard keeper.
        QTest::qWait(50);
        QCOMPARE(copied.count() + dragged.count(), 0);
        QGuiApplication::clipboard()->setText("dragged over");
        QTRY_COMPARE(copied.count(), 1);
        QCOMPARE(dragged.count(), 1);
    }

    void readsCopiesOnWayland() {
        FakeWayland desktop;
        Reading reading;
        QVERIFY(reading.clipboard);
        desktop.copy({{"text/plain;charset=utf-8", FakeWayland::writes("één")}, {"text/plain", FakeWayland::writes("?")}});
        QTRY_COMPARE(reading.found.size(), 1);
        QCOMPARE(reading.found.at(0).text, std::optional<QString>(QStringLiteral("één")));
        const QByteArray png = Pictures::noise(1000, 1000, 1); // Far more than fits in a pipe at once.
        desktop.copy({{"image/png", FakeWayland::writes(png)}});
        QTRY_COMPARE(reading.found.size(), 2);
        QVERIFY(reading.found.at(1).image && reading.found.at(1).image->png == png);
        desktop.copy({{"text/plain", FakeWayland::writes("hunter2")}, {"x-kde-passwordManagerHint", FakeWayland::writes("secret")}});
        QTRY_COMPARE(reading.found.size(), 3);
        QVERIFY(reading.found.at(2).isPrivate && !reading.found.at(2).text);

        QTemporaryDir folder;
        write(folder.filePath("a file"), "12345");
        desktop.copy({{"text/uri-list", FakeWayland::writes(QUrl::fromLocalFile(folder.filePath("a file")).toEncoded() + "\r\n")},
                      {"text/plain", FakeWayland::writes("a file")}});
        QTRY_COMPARE(reading.found.size(), 4);
        QVERIFY(reading.found.at(3).files && !reading.found.at(3).text);
        QCOMPARE(reading.found.at(3).files->paths, QStringList(folder.filePath("a file")));
        QCOMPARE(reading.found.at(3).files->size, 5);
    }

    void aCopyWithoutAnEndIsCutOff() {
        FakeWayland desktop;
        Reading reading;
        std::atomic<qint64> sent = 0;
        const FakeWayland::Writer endless = [&sent](int file) {
            const QByteArray part(64 * 1024, 'x');
            while (::write(file, part.constData(), size_t(part.size())) > 0)
                sent += part.size();
            ::close(file);
        };
        desktop.copy({{"text/plain", endless}});
        QTRY_COMPARE(reading.found.size(), 1);
        QVERIFY(!reading.found.at(0).text);
        QTest::qWait(50);
        QVERIFY(sent <= 3 * CopyReader::MaxTextLength + 1024 * 1024);
        sent = 0;
        desktop.copy({{"image/png", endless}});
        QTRY_COMPARE(reading.found.size(), 2);
        QVERIFY(reading.found.at(1).refusedImage);
        QTest::qWait(50);
        QVERIFY(sent <= ClipImage::MaxBytes + 1024 * 1024);
        sent = 0;
        desktop.copy({{"text/uri-list", endless}});
        QTRY_COMPARE(reading.found.size(), 3);
        QVERIFY(!reading.found.at(2).files);
        QTest::qWait(50);
        QVERIFY(sent <= ClipFiles::MaxListBytes + 1024 * 1024);
    }

    void anAppThatSendsNothingHoldsNothingUp() {
        FakeWayland desktop;
        Reading reading;
        const FakeWayland::Writer silent = [](int file) {
            QThread::sleep(5);
            ::close(file);
        };
        desktop.copy({{"text/plain", silent}});
        QTest::qWait(200);
        QCOMPARE(reading.found.size(), 0);
        // Something newer does not wait for it.
        reading.sinceStart.restart();
        desktop.copy({{"text/plain", FakeWayland::writes("newer")}});
        QTRY_COMPARE(reading.found.size(), 1);
        QVERIFY(reading.sinceStart.elapsed() < 1000);
        QCOMPARE(reading.found.at(0).text, std::optional<QString>("newer"));
        // On its own it is given up after a while.
        desktop.copy({{"text/plain", silent}});
        QTRY_COMPARE_WITH_TIMEOUT(reading.found.size(), 2, 4500);
        QVERIFY(!reading.found.at(1).text);
        // Quitting does not wait for it either.
        desktop.copy({{"text/plain", silent}});
        QTest::qWait(200);
        reading.sinceStart.restart();
        reading.clipboard.reset();
        QVERIFY(reading.sinceStart.elapsed() < 1000);
    }

    // bin/ubuntu has the server for this, and GNOME is where Clippie runs on X11.
    void readsCopiesOnX11WithinTheLimits() {
        if (!FakeX11::isInstalled())
            QSKIP("Needs Xvfb, which the container of bin/ubuntu has");
        FakeX11 desktop;
        X11Clipboard clipboard;
        QList<FoundCopy> found;
        connect(&clipboard, &ClipboardReader::found, this, [&](QClipboard::Mode, const FoundCopy &copy) { found << copy; });
        const auto read = [&] { clipboard.read(QClipboard::Clipboard, {.privateText = false, .image = true, .files = true}); };

        desktop.copy({{"UTF8_STRING", "één"}, {"STRING", "?"}});
        read();
        QTRY_COMPARE(found.size(), 1);
        QCOMPARE(found.at(0).text, std::optional<QString>(QStringLiteral("één")));

        const QByteArray png = Pictures::noise(1000, 1000, 1);
        qsizetype sent = 0;
        desktop.copy({}, {{"image/png", [&] {
            const QByteArray part = png.sliced(sent, std::min<qsizetype>(100'000, png.size() - sent));
            sent += part.size();
            return part;
        }}});
        read();
        QTRY_COMPARE(found.size(), 2);
        QVERIFY(found.at(1).image && found.at(1).image->png == png);

        // Without an end, in parts.
        std::atomic<qint64> endless = 0;
        const auto never = [&endless] {
            endless += 256 * 1024;
            return QByteArray(256 * 1024, 'x');
        };
        desktop.copy({}, {{"image/png", never}});
        read();
        QTRY_COMPARE(found.size(), 3);
        QVERIFY(found.at(2).refusedImage);
        QVERIFY(endless <= ClipImage::MaxBytes + 1024 * 1024);

        // Too large at once.
        desktop.copy({{"UTF8_STRING", QByteArray(4 * 1024 * 1024, 'x')}});
        read();
        QTRY_COMPARE(found.size(), 4);
        QVERIFY(!found.at(3).text && !found.at(3).isEmpty);

        desktop.copy({{"UTF8_STRING", "hunter2"}, {"x-kde-passwordManagerHint", "secret"}});
        read();
        QTRY_COMPARE(found.size(), 5);
        QVERIFY(found.at(4).isPrivate && !found.at(4).text);

        desktop.copy({{"UTF8_STRING", "/etc/hostname"}, {"text/uri-list", "file:///etc/hostname\r\n"}, {"x-special/gnome-copied-files", "copy\nfile:///etc/hostname"}});
        read();
        QTRY_COMPARE(found.size(), 6);
        QVERIFY(found.at(5).files && !found.at(5).text);
    }

    static void copyImageElsewhere(const QByteArray &png) {
        auto *data = new QMimeData;
        data->setData("image/png", png);
        QGuiApplication::clipboard()->setMimeData(data);
    }

    void copiedImagesAreReported() {
        ClipboardMonitor clipboard;
        QSignalSpy copied(&clipboard, &ClipboardMonitor::imageCopied);
        QSignalSpy refused(&clipboard, &ClipboardMonitor::imageRefused);
        const QByteArray red = Pictures::plain(30, 20, Qt::red);
        copyImageElsewhere(red);
        QTRY_COMPARE(copied.count(), 1);
        QCOMPARE(copied.at(0).at(0).value<ClipImage>().png, red);
        copyImageElsewhere("no image");
        QTRY_COMPARE(refused.count(), 1);

        // Only the last of several counts, also when an earlier one takes longer.
        copyImageElsewhere(Pictures::noise(1500, 1500, 1));
        QGuiApplication::clipboard()->setText("newer");
        QTest::qWait(500);
        QCOMPARE(copied.count(), 1);

        clipboard.setPaused(true);
        copyImageElsewhere(red);
        QTest::qWait(100);
        QCOMPARE(copied.count(), 1);
    }

    void pastesAnImageWithoutSavingItAgain() {
        QTemporaryDir directory;
        ClipboardMonitor clipboard;
        QSignalSpy copied(&clipboard, &ClipboardMonitor::imageCopied);
        FakeHyprland hyprland(directory);
        HyprlandPaster paster(clipboard, hyprland.session(directory, keymapOf("us")));
        const QByteArray red = Pictures::plain(30, 20, Qt::red);
        clipboard.setPrivateText("hunter2");
        paster.pasteImage(red);
        QTRY_VERIFY(!paster.busy());
        QCOMPARE(paster.problem(), QString());
        QVERIFY(hyprland.strokes.isEmpty() && logOf(directory).contains("send_key_state"));
        QCOMPARE(QGuiApplication::clipboard()->mimeData()->data("image/png"), red);
        copyImageElsewhere(red); // As a clipboard keeper puts it back, without Clippie's mark.
        QTest::qWait(200);
        QCOMPARE(copied.count(), 0);
        copyImageElsewhere(Pictures::plain(30, 20, Qt::blue));
        QTRY_COMPARE(copied.count(), 1);
    }

    static void copyFilesElsewhere(const QStringList &paths) {
        QList<QUrl> urls;
        for (const QString &path : paths)
            urls << QUrl::fromLocalFile(path);
        auto *data = new QMimeData;
        data->setUrls(urls);
        data->setText(paths.join('\n')); // As file managers do.
        QGuiApplication::clipboard()->setMimeData(data);
    }

    void copiedFilesAreReported() {
        QTemporaryDir folder;
        write(folder.filePath("a"), "123");
        ClipboardMonitor clipboard;
        QSignalSpy files(&clipboard, &ClipboardMonitor::filesCopied), texts(&clipboard, &ClipboardMonitor::textCopied);
        copyFilesElsewhere({folder.filePath("a")});
        QTRY_COMPARE(files.count(), 1);
        QCOMPARE(files.at(0).at(0).value<ClipFiles>().paths, QStringList(folder.filePath("a")));
        QCOMPARE(files.at(0).at(0).value<ClipFiles>().size, 3);
        clipboard.setPaused(true);
        copyFilesElsewhere({folder.path()});
        QTest::qWait(100);
        QCOMPARE(files.count(), 1);
        QCOMPARE(texts.count(), 0); // That signal is what goes to other devices.
    }

    void pastesFilesThatAreStillThere() {
        QTemporaryDir directory, folder;
        const QString here = folder.filePath("it's here"), gone = folder.filePath("gone");
        write(here, "1");
        ClipboardMonitor clipboard;
        QSignalSpy files(&clipboard, &ClipboardMonitor::filesCopied), texts(&clipboard, &ClipboardMonitor::textCopied);
        FakeHyprland hyprland(directory);
        HyprlandPaster paster(clipboard, hyprland.session(directory, keymapOf("us")));
        paster.pasteFiles(*ClipFiles::fromPaths({here}));
        QTRY_VERIFY(!paster.busy());
        QCOMPARE(paster.problem(), QString());
        QVERIFY(hyprland.strokes.isEmpty() && logOf(directory).contains("send_key_state"));
        const QMimeData *placed = QGuiApplication::clipboard()->mimeData();
        QCOMPARE(placed->urls(), QList<QUrl>{QUrl::fromLocalFile(here)});
        QCOMPARE(placed->text(), here);
        QCOMPARE(placed->data("x-special/gnome-copied-files"), "copy\n" + QUrl::fromLocalFile(here).toEncoded());
        copyFilesElsewhere({here}); // As a clipboard keeper puts them back, without Clippie's mark.
        QTest::qWait(200);
        QCOMPARE(files.count(), 0);

        paster.pasteFiles(*ClipFiles::fromPaths({gone, here}));
        QTRY_VERIFY(!paster.busy());
        QVERIFY(paster.problem().startsWith("Some of those files"));
        QCOMPARE(QGuiApplication::clipboard()->mimeData()->urls(), QList<QUrl>{QUrl::fromLocalFile(here)});

        QGuiApplication::clipboard()->setText("of the user");
        QFile::remove(directory.filePath("log"));
        paster.pasteFiles(*ClipFiles::fromPaths({gone}));
        paster.paste("next"); // Waits for its turn, and still arrives.
        QTRY_VERIFY(!paster.problem().isEmpty() && paster.problem().startsWith("Nothing was pasted"));
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("of the user"));
        QTRY_COMPARE(hyprland.strokes.size(), 4);
        QTRY_VERIFY(!paster.busy());
        QCOMPARE(paster.problem(), QString());
    }

    void filesBecomeOneQuotedLineInATerminal() {
        QTemporaryDir directory, folder;
        const QString spaced = folder.filePath("a $(id)"), plain = folder.filePath("b");
        write(spaced, "1");
        write(plain, "1");
        ClipboardMonitor clipboard;
        HyprlandPaster paster(clipboard, {fakeHyprctl(directory, R"({"address":"0x1","class":"foot"})"), {}, {}});
        paster.pasteFiles(*ClipFiles::fromPaths({spaced, plain}));
        QTRY_VERIFY(!paster.busy());
        QVERIFY(logOf(directory).contains("CTRL SHIFT") && !logOf(directory).contains("$(id)"));
        QCOMPARE(QGuiApplication::clipboard()->text(), "'" + spaced + "' " + plain);
        QVERIFY(!QGuiApplication::clipboard()->mimeData()->hasUrls());
    }

    static void copyAsPasswordManager(const QString &text) {
        auto *data = new QMimeData;
        data->setText(text);
        data->setData("x-kde-passwordManagerHint", "secret");
        QGuiApplication::clipboard()->setMimeData(data);
    }

    void privateCopiesAreReportedOnlyWhenAllowed() {
        ClipboardMonitor clipboard;
        QSignalSpy copied(&clipboard, &ClipboardMonitor::textCopied);
        QSignalSpy secret(&clipboard, &ClipboardMonitor::privateTextCopied);
        copyAsPasswordManager("hunter2");
        QTest::qWait(50);
        QCOMPARE(secret.count(), 0);
        clipboard.setReportsPrivate(true);
        copyAsPasswordManager("hunter3");
        QTRY_COMPARE(secret.count(), 1);
        QCOMPARE(secret.at(0).at(0).toString(), QStringLiteral("hunter3"));
        clipboard.setPaused(true);
        copyAsPasswordManager("hunter4");
        QTest::qWait(50);
        QCOMPARE(secret.count(), 1);
        QCOMPARE(copied.count(), 0); // That signal is what the history saves.
    }

    void aReceivedPasswordStaysPrivateAndDisappears() {
        ClipboardMonitor clipboard(nullptr, 300);
        clipboard.setReportsPrivate(true);
        QSignalSpy copied(&clipboard, &ClipboardMonitor::textCopied);
        QSignalSpy secret(&clipboard, &ClipboardMonitor::privateTextCopied);
        const auto text = [] { return QGuiApplication::clipboard()->text(); };
        clipboard.setPrivateText("hunter2");
        QCOMPARE(text(), QStringLiteral("hunter2"));
        QVERIFY(isMarkedPrivate());
        QTRY_COMPARE(text(), QString());
        QCOMPARE(copied.count() + secret.count(), 0); // Not saved, and not sent back.

        clipboard.setPrivateText("hunter2");
        QTest::qWait(50);
        QGuiApplication::clipboard()->setText("copied by the user");
        QTest::qWait(500);
        QCOMPARE(text(), QStringLiteral("copied by the user"));
        QCOMPARE(copied.count(), 1);
    }

    void aReceivedPasswordDisappearsWhilePausedAndOnQuitting() {
        const auto text = [] { return QGuiApplication::clipboard()->text(); };
        ClipboardMonitor clipboard(nullptr, 300);
        clipboard.setPrivateText("hunter2");
        clipboard.setPaused(true);
        copyAsPasswordManager("hunter2"); // As a clipboard keeper reports it again.
        QTRY_COMPARE(text(), QString());

        clipboard.setPrivateText("hunter3");
        QGuiApplication::clipboard()->setText("copied by the user");
        QTest::qWait(500);
        QCOMPARE(text(), QStringLiteral("copied by the user"));
        {
            ClipboardMonitor quitting;
            quitting.setPrivateText("hunter4");
        }
        QCOMPARE(text(), QString());
    }

    void aDragWithoutNewSelectionCopiesNothing() {
        ClipboardMonitor clipboard;
        QSignalSpy copied(&clipboard, &ClipboardMonitor::selectionCopied);
        clipboard.beginSelection();
        clipboard.finishSelection({0, 0, 10, 10});
        QTest::qWait(250);
        QCOMPARE(copied.count(), 0);
    }
};

QTEST_MAIN(LinuxTests)
#include "linux_tests.moc"
