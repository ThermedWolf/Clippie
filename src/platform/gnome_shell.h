#pragma once

#include <QDBusConnection>
#include <QDBusPendingCall>
#include <QDBusServiceWatcher>
#include <QHash>
#include <QObject>
#include <QRect>
#include <QStringList>
#include <functional>

class QScreen;

// Clippie's extension for GNOME Shell, in share/gnome. GNOME gives an app no global
// shortcuts and no way to type in another app, so the extension does that and tells
// about it here over D-Bus.
class GnomeShell : public QObject {
    Q_OBJECT

public:
    static constexpr auto ExtensionId = "clippie@thermedwolf.github.io";

    // Whether this is a GNOME desktop, such as Ubuntu's.
    static bool isDesktop();
    // The extension of this desktop, or null on another one. Lives as long as the app.
    static GnomeShell *instance();
    // Tests pass a bus of their own.
    explicit GnomeShell(const QDBusConnection &bus = QDBusConnection::sessionBus(), QObject *parent = nullptr);

    // Only until it was turned on once: after that, one that is off was turned off by the user.
    void setMayTurnOn(bool may) { m_mayTurnOn = may; }

    // What to hand it at each start; it answers with the keys that are taken.
    void start(const QVariantMap &options);
    using Finished = std::function<void(const QDBusPendingCall &)>;
    void call(QObject *context, const QString &method, const QVariantList &arguments, const Finished &finished = {});

    // Presses the copy keys in the active app, once the user holds no keys.
    void copySelection();

    // The arrow keys for the hovered bar, and those for a window that has taken the
    // keyboard. The app below keeps the real keyboard, and gets every other key.
    void catchArrows(Qt::Edges arrows);
    // Whether that window also takes 1 to 9.
    void setCatchesDigits(bool catches);
    void giveKeyboardTo(QObject *window);
    void takeKeyboardFrom(QObject *window);

    bool isFullscreen(const QString &screenName) const { return m_fullscreen.contains(screenName); }

    // What the panel and the dock leave free, or nothing while that is not known. The one of
    // QScreen is no use here: Qt scales where it starts only some of the time.
    QRect workArea(const QScreen &screen) const;

    // The names of the extension that are turned on, as `gsettings` prints and reads them.
    static QString withExtension(const QString &enabled);

signals:
    // `taken` are names of `shortcuts` in the options.
    void started(const QStringList &taken);
    // The screen locked, or the extension was turned off.
    void stopped();
    // The extension cannot be used yet: GNOME only finds it at the next login.
    void loginNeeded();
    void failed();
    // The extension does not support this version of GNOME.
    void unsupported();
    void turnedOn();
    void turnedOffByUser();
    void shortcutPressed(const QString &name, const QRect &target);
    void arrowPressed(Qt::Edge direction);
    // What HeldKeys in the extension tells: "hold", "release", "drag-start" and so on.
    void keysEvent(const QString &name, const QString &detail, const QRect &area);
    void fullscreenChanged();
    void workAreasChanged();
    void focusChanged();

private slots:
    void receive(const QString &name, const QString &detail, const QString &monitor, const QList<int> &area);
    void extensionChanged(const QString &id, const QVariantMap &extension);

private:
    void begin();
    void findExtension();
    // Whether GNOME says that the extension cannot run.
    bool reportProblem(const QVariantMap &extension);
    void turnOn();
    void turnOnAtNextLogin();
    void applyKeys();
    void keyPressed(const QString &name);

    QDBusConnection m_bus;
    QDBusServiceWatcher m_watcher;
    QVariantMap m_options;
    Qt::Edges m_arrows;
    bool m_catchesDigits = false;
    QObject *m_keyboardOwner = nullptr;
    QStringList m_fullscreen;
    // By the name of the screen, as the extension told them.
    QHash<QString, QList<int>> m_workAreas;
    QStringList m_caught;
    bool m_running = false;
    bool m_mayTurnOn = true;
};
