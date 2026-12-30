#include "gnome_shell.h"

#include <QCoreApplication>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFocusEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPointer>
#include <QProcess>
#include <QScreen>
#include <algorithm>

#include "shortcut_keys.h"

namespace {

// Raise this together with the one in extension.js when the interface changes.
constexpr uint Protocol = 3;
constexpr auto Service = "io.github.thermedwolf.Clippie.Shell";
// The extension runs inside GNOME Shell, so this name reaches it as well. Its own name is free
// while the screen is locked, and another program could take that to receive copies.
constexpr auto Shell = "org.gnome.Shell";
constexpr auto Path = "/io/github/thermedwolf/Clippie/Shell";
constexpr auto ExtensionsPath = "/org/gnome/Shell";
constexpr auto Extensions = "org.gnome.Shell.Extensions";
constexpr auto OtherVersionError = "io.github.thermedwolf.Clippie.Shell.OtherVersion";

// How GNOME numbers the states of an extension.
constexpr int ErrorState = 3;
constexpr int OutOfDateState = 4;

QDBusMessage extensionCall(const char *method) {
    auto message = QDBusMessage::createMethodCall(QLatin1String(Shell), QLatin1String(ExtensionsPath), QLatin1String(Extensions),
                                                  QLatin1String(method));
    message.setArguments({QLatin1String(GnomeShell::ExtensionId)});
    return message;
}

struct CaughtKey {
    const char *name; // As GNOME calls it.
    Qt::Key key;
    Qt::Edge direction = {}; // Only of an arrow.
};
constexpr CaughtKey CaughtKeys[]{
    {"Left", Qt::Key_Left, Qt::LeftEdge}, {"Right", Qt::Key_Right, Qt::RightEdge},
    {"Up", Qt::Key_Up, Qt::TopEdge},      {"Down", Qt::Key_Down, Qt::BottomEdge},
    {"Return", Qt::Key_Return},           {"KP_Enter", Qt::Key_Enter},
    {"Escape", Qt::Key_Escape},
};

constexpr int Digits = 9;

// The one of these that the extension calls `name`, or 0.
int digitNamed(const QString &name) {
    for (int digit = 1; digit <= Digits; ++digit)
        if (name == ShortcutKeys::gnomeDigit(digit))
            return digit;
    return 0;
}

// The extension tells a place as the size of the monitor and the area within it. Qt may
// count the pixels of that screen in another way.
QRect onScreen(const QString &monitor, const QList<int> &area) {
    if (area.size() != 6 || area.at(0) <= 0 || area.at(1) <= 0)
        return {};
    const auto screens = QGuiApplication::screens();
    const auto found = std::ranges::find(screens, monitor, &QScreen::name);
    const QScreen *screen = found == screens.end() ? QGuiApplication::primaryScreen() : *found;
    if (!screen)
        return {};
    const QRect place = screen->geometry();
    const double across = double(place.width()) / area.at(0);
    const double down = double(place.height()) / area.at(1);
    return QRect(place.x() + qRound(area.at(2) * across), place.y() + qRound(area.at(3) * down),
                 qRound(area.at(4) * across), qRound(area.at(5) * down));
}

} // namespace

bool GnomeShell::isDesktop() {
    return qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(u':').contains(QLatin1String("GNOME"), Qt::CaseInsensitive);
}

GnomeShell *GnomeShell::instance() {
    static GnomeShell *shell = isDesktop() ? new GnomeShell(QDBusConnection::sessionBus(), qApp) : nullptr;
    return shell;
}

GnomeShell::GnomeShell(const QDBusConnection &bus, QObject *parent)
    : QObject(parent), m_bus(bus), m_watcher(QLatin1String(Service), bus) {
    qDBusRegisterMetaType<QMap<QString, QString>>(); // The shortcuts.
    m_bus.connect(QLatin1String(Shell), QLatin1String(Path), QLatin1String(Service), QStringLiteral("Event"), this,
                  SLOT(receive(QString, QString, QString, QList<int>)));
    m_bus.connect(QLatin1String(Shell), QLatin1String(ExtensionsPath), QLatin1String(Extensions),
                  QStringLiteral("ExtensionStateChanged"), this, SLOT(extensionChanged(QString, QVariantMap)));
    connect(&m_watcher, &QDBusServiceWatcher::serviceRegistered, this, &GnomeShell::begin);
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        m_running = false;
        m_fullscreen.clear();
        emit fullscreenChanged();
        emit stopped();
    });
}

void GnomeShell::start(const QVariantMap &options) {
    const bool first = m_options.isEmpty();
    m_options = options;
    if (m_bus.interface()->isServiceRegistered(QLatin1String(Service)))
        begin();
    else if (first)
        findExtension();
}

void GnomeShell::call(QObject *context, const QString &method, const QVariantList &arguments, const Finished &finished) {
    auto message = QDBusMessage::createMethodCall(QLatin1String(Shell), QLatin1String(Path), QLatin1String(Service), method);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message), context);
    connect(watcher, &QDBusPendingCallWatcher::finished, context, [watcher, finished] {
        if (finished)
            finished(*watcher);
        watcher->deleteLater();
    });
}

void GnomeShell::begin() {
    if (m_options.isEmpty())
        return; // The keys are not known yet; start() comes back here.
    call(this, QStringLiteral("Start"), {Protocol, m_options}, [this](const QDBusPendingCall &answer) {
        const QDBusPendingReply<QStringList> reply = answer;
        if (reply.isError()) {
            qWarning("GNOME extension: %s", qPrintable(reply.error().message()));
            if (reply.error().name() == QLatin1String(OtherVersionError))
                emit loginNeeded();
            else
                emit failed();
            return;
        }
        m_running = true;
        m_caught.clear();
        applyKeys();
        emit started(reply.value());
    });
}

void GnomeShell::findExtension() {
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(extensionCall("GetExtensionInfo")), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        watcher->deleteLater();
        // Empty when GNOME does not know it yet.
        const QVariantMap extension = reply.isError() ? QVariantMap() : reply.value();
        if (extension.isEmpty()) {
            turnOnAtNextLogin();
        } else if (reportProblem(extension) || extension.value("enabled").toBool()) {
            return; // When it is on, GNOME starts it by itself, such as after unlocking the screen.
        } else if (m_mayTurnOn) {
            turnOn();
        } else {
            qWarning("GNOME extension: the user turned it off");
            emit turnedOffByUser();
        }
    });
}

bool GnomeShell::reportProblem(const QVariantMap &extension) {
    const int state = extension.value("state").toInt();
    if (state == OutOfDateState) {
        qWarning("GNOME extension: this version of GNOME is not supported");
        emit unsupported();
    } else if (state == ErrorState) {
        qWarning("GNOME extension: %s", qPrintable(extension.value("error").toString()));
        emit failed();
    }
    return state == OutOfDateState || state == ErrorState;
}

// GNOME only finds out that an extension cannot start while it turns it on.
void GnomeShell::extensionChanged(const QString &id, const QVariantMap &extension) {
    if (id == QLatin1String(ExtensionId))
        reportProblem(extension);
}

// It came with Clippie, but GNOME starts no extension by itself.
void GnomeShell::turnOn() {
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(extensionCall("EnableExtension")), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        const QDBusPendingReply<bool> known = *watcher;
        watcher->deleteLater();
        // When it is known it starts now, and the watcher notices.
        if (known.isError() || !known.value())
            turnOnAtNextLogin();
        else
            emit turnedOn();
    });
}

void GnomeShell::turnOnAtNextLogin() {
    emit loginNeeded();
    if (!m_mayTurnOn)
        return;
    const QStringList setting{QStringLiteral("org.gnome.shell"), QStringLiteral("enabled-extensions")};
    auto *read = new QProcess(this);
    connect(read, &QProcess::finished, this, [this, read, setting](int code) {
        read->deleteLater();
        const QString enabled = QString::fromUtf8(read->readAllStandardOutput()).trimmed();
        const QString wanted = withExtension(enabled);
        if (code != 0)
            return;
        if (wanted == enabled
            || QProcess::startDetached(QStringLiteral("gsettings"), QStringList{QStringLiteral("set")} + setting + QStringList{wanted}))
            emit turnedOn();
    });
    read->start(QStringLiteral("gsettings"), QStringList{QStringLiteral("get")} + setting);
}

QString GnomeShell::withExtension(const QString &enabled) {
    const QString name = QStringLiteral("'%1'").arg(QLatin1String(ExtensionId));
    if (enabled.contains(name) || !enabled.endsWith(u']'))
        return enabled;
    const QString others = enabled.section(u'[', 1).chopped(1);
    return others.isEmpty() ? QStringLiteral("[%1]").arg(name) : QStringLiteral("[%1, %2]").arg(others, name);
}

QRect GnomeShell::workArea(const QScreen &screen) const {
    return onScreen(screen.name(), m_workAreas.value(screen.name()));
}

void GnomeShell::copySelection() {
    call(this, QStringLiteral("Copy"), {});
}

void GnomeShell::catchArrows(Qt::Edges arrows) {
    m_arrows = arrows;
    applyKeys();
}

void GnomeShell::setCatchesDigits(bool catches) {
    m_catchesDigits = catches;
    applyKeys();
}

void GnomeShell::giveKeyboardTo(QObject *window) {
    m_keyboardOwner = window;
    // Items only take keys in a window that has the focus.
    QFocusEvent focus(QEvent::FocusIn);
    QCoreApplication::sendEvent(window, &focus);
    applyKeys();
}

void GnomeShell::takeKeyboardFrom(QObject *window) {
    if (m_keyboardOwner != window)
        return;
    m_keyboardOwner = nullptr;
    applyKeys();
}

void GnomeShell::applyKeys() {
    QStringList keys;
    for (const CaughtKey &known : CaughtKeys)
        if (m_keyboardOwner || (known.direction && m_arrows.testFlag(known.direction)))
            keys << QLatin1String(known.name);
    for (int digit = 1; m_keyboardOwner && m_catchesDigits && digit <= Digits; ++digit)
        keys << ShortcutKeys::gnomeDigit(digit);
    if (!m_running || keys == m_caught)
        return;
    m_caught = keys;
    call(this, QStringLiteral("CatchKeys"), {keys});
}

void GnomeShell::keyPressed(const QString &name) {
    const auto found = std::ranges::find_if(CaughtKeys, [&](const CaughtKey &known) { return name == QLatin1String(known.name); });
    const bool known = found != std::end(CaughtKeys);
    const int digit = digitNamed(name);
    if (!known && !digit)
        return;
    if (!m_keyboardOwner) {
        if (known && found->direction)
            emit arrowPressed(found->direction);
        return;
    }
    // The first of these may close the window's part that takes keys.
    const QPointer<QObject> owner = m_keyboardOwner;
    for (const QEvent::Type type : {QEvent::KeyPress, QEvent::KeyRelease}) {
        QKeyEvent event(type, known ? found->key : Qt::Key_0 + digit, Qt::NoModifier);
        if (owner)
            QCoreApplication::sendEvent(owner, &event);
    }
}

void GnomeShell::receive(const QString &name, const QString &detail, const QString &monitor, const QList<int> &area) {
    if (name == QLatin1String("key")) {
        keyPressed(detail);
    } else if (name == QLatin1String("shortcut")) {
        emit shortcutPressed(detail, onScreen(monitor, area));
    } else if (name == QLatin1String("fullscreen")) {
        m_fullscreen = detail.split(u' ', Qt::SkipEmptyParts);
        emit fullscreenChanged();
    } else if (name == QLatin1String("work-area")) {
        m_workAreas.insert(monitor, area);
        emit workAreasChanged();
    } else if (name == QLatin1String("focus-changed")) {
        emit focusChanged();
    } else {
        emit keysEvent(name, detail, onScreen(monitor, area));
    }
}
