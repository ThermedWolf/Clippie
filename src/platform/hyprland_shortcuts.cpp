#include "hyprland_shortcuts.h"

#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <algorithm>
#include <iterator>
#include <utility>

#include "hyprctl.h"

namespace {

constexpr int FirstDigitKeycode = 10;
constexpr auto OurDescription = "Clippie: ";
constexpr auto MessagePrefix = "custom>>clippie:";
constexpr auto StopScript = "if clippie then clippie.stop() end";
constexpr int FirstReconnectMs = 1000;
constexpr int SlowestReconnectMs = 60000;
constexpr int ArrowRetryMs = 1000;

QString sessionScript() {
    QFile file(QStringLiteral(":/clippie/hyprland_session.lua"));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

struct Arrow {
    int keycode;
    const char *name; // As the script calls it.
    Qt::Edge direction;
    void (Shortcuts::*pressed)();
};

// They are used on their own, without other keys.
constexpr Arrow Arrows[]{{113, "Left", Qt::LeftEdge, &Shortcuts::leftPressed},
                         {114, "Right", Qt::RightEdge, &Shortcuts::rightPressed},
                         {111, "Up", Qt::TopEdge, &Shortcuts::upPressed},
                         {116, "Down", Qt::BottomEdge, &Shortcuts::downPressed}};

bool isArrow(const QString &key) {
    return std::any_of(std::begin(Arrows), std::end(Arrows), [&](const Arrow &arrow) { return key == QLatin1String(arrow.name); });
}

// The Lua table with those the bar uses.
QString arrowTable(Qt::Edges arrows) {
    QString table;
    for (const Arrow &arrow : Arrows)
        if (arrows & arrow.direction)
            table += QStringLiteral("%1 = true, ").arg(QLatin1String(arrow.name));
    return QStringLiteral("{ %1}").arg(table);
}

// The key part of a binding, always spelled the same way. Configs may name keys
// by keycode instead.
QString keyOf(const QJsonObject &bind) {
    const int digit = bind.value("keycode").toInt() - FirstDigitKeycode + 1;
    if (digit >= 1 && digit <= Shortcuts::PasteShortcuts)
        return QString::number(digit);
    const QString key = bind.value("key").toString();
    for (const Arrow &arrow : Arrows)
        if (bind.value("keycode").toInt() == arrow.keycode || key.compare(QLatin1String(arrow.name), Qt::CaseInsensitive) == 0)
            return QString::fromLatin1(arrow.name);
    return key.size() == 1 ? key.toUpper() : key;
}

bool isOurKey(const QString &key, const QString &historyKey) {
    if (key == QLatin1String(Shortcuts::DragKey) || key == historyKey)
        return true;
    return key.size() == 1 && key.at(0) >= u'1' && key.at(0) <= u'9';
}

// Missing arrow keys are no problem worth reporting: the bar works without them.
QStringList shortcutsIn(QStringList keys) {
    keys.removeIf(isArrow);
    return keys;
}

int modifierMask(const QStringList &modifiers) {
    static const QHash<QString, int> bits{{"SHIFT", 1}, {"CTRL", 4}, {"ALT", 8}, {"SUPER", 64}};
    int mask = 0;
    for (const QString &modifier : modifiers)
        mask |= bits.value(modifier);
    return mask;
}

QString quotedList(const QStringList &items) {
    return items.isEmpty() ? QString() : u'"' + items.join(QStringLiteral("\", \"")) + u'"';
}

// The last four words of a message: x, y, width and height.
QRect areaIn(const QList<QByteArray> &words) {
    const auto number = [&](int fromEnd) { return words.at(words.size() - fromEnd).toInt(); };
    return QRect(number(4), number(3), number(2), number(1));
}

} // namespace

HyprlandShortcuts::HyprlandShortcuts(const QString &hyprctl, const QString &eventSocket, QObject *parent)
    : Shortcuts(parent), m_hyprctl(hyprctl), m_eventSocket(eventSocket) {
    if (m_hyprctl.isEmpty()) {
        m_hyprctl = Hyprctl::executable();
        m_eventSocket = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/"
                      + qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE") + "/.socket2.sock";
    }
    if (m_hyprctl.isEmpty())
        return;

    connect(&m_events, &QLocalSocket::readyRead, this, &HyprlandShortcuts::readEvents);
    connect(&m_events, &QLocalSocket::connected, this, [this] {
        m_reconnect.setInterval(FirstReconnectMs);
        addShortcuts();
    });
    m_reconnect.setSingleShot(true);
    m_reconnect.setInterval(FirstReconnectMs);
    connect(&m_events, &QLocalSocket::disconnected, &m_reconnect, qOverload<>(&QTimer::start));
    connect(&m_events, &QLocalSocket::errorOccurred, &m_reconnect, qOverload<>(&QTimer::start));
    connect(&m_reconnect, &QTimer::timeout, this, [this] {
        m_reconnect.setInterval(std::min(m_reconnect.interval() * 2, SlowestReconnectMs));
        m_events.abort();
        m_events.connectToServer(m_eventSocket, QIODevice::ReadOnly);
    });
    m_events.connectToServer(m_eventSocket, QIODevice::ReadOnly);
}

HyprlandShortcuts::~HyprlandShortcuts() {
    m_events.disconnect(this);
    m_events.disconnect(&m_reconnect);
    // Leaves no dead shortcuts behind once Clippie is gone.
    if (m_added)
        QProcess::startDetached(m_hyprctl, {QStringLiteral("eval"), QString::fromLatin1(StopScript)});
}

void HyprlandShortcuts::applyKeys() {
    if (m_events.state() == QLocalSocket::ConnectedState)
        addShortcuts();
}

void HyprlandShortcuts::applyArrows() {
    // Calls that overlap could arrive in the wrong order and leave the arrow keys
    // with the bar. finishAdding() comes back here.
    if (m_adding || !m_added || m_arrowsCaught == caughtArrows())
        return;
    m_adding = true;
    m_arrowsCaught = caughtArrows();
    const QString script = QStringLiteral("if clippie then clippie.catch_arrows(%1) end").arg(arrowTable(caughtArrows()));
    Hyprctl::run(this, m_hyprctl, {"eval", script}, [this](bool told, const QByteArray &) {
        if (told) {
            finishRun();
            return;
        }
        // The keys must not stay with the bar because of one failed call.
        m_arrowsCaught.reset();
        m_adding = false;
        if (std::exchange(m_addAgain, false))
            addShortcuts();
        else
            QTimer::singleShot(ArrowRetryMs, this, &HyprlandShortcuts::applyArrows);
    });
}

QStringList HyprlandShortcuts::takenKeys(const QByteArray &bindsJson, const QStringList &modifiers,
                                         const QString &historyKey) {
    QStringList taken;
    const int mask = modifierMask(modifiers);
    const QJsonArray binds = QJsonDocument::fromJson(bindsJson).array();
    for (const auto &value : binds) {
        const QJsonObject bind = value.toObject();
        const QString key = keyOf(bind);
        // A binding inside a submap only applies while that submap is active.
        const bool alwaysActive = bind.value("submap").toString().isEmpty();
        const bool ours = bind.value("description").toString().startsWith(QLatin1String(OurDescription));
        const int held = bind.value("modmask").toInt();
        const bool sameShortcut = (held == mask && isOurKey(key, historyKey)) || (held == 0 && isArrow(key));
        if (sameShortcut && alwaysActive && !ours && !taken.contains(key))
            taken << key;
    }
    return taken;
}

void HyprlandShortcuts::readEvents() {
    while (m_events.canReadLine()) {
        const QByteArray event = m_events.readLine().trimmed();
        if (event.startsWith(MessagePrefix))
            handleMessage(event.mid(qstrlen(MessagePrefix)));
        else if (event.startsWith("configreloaded>>")) {
            // A reload drops every binding added at run time, also the one that
            // would have told that the keys were let go.
            emit keysReleased();
            addShortcuts();
        }
    }
}

void HyprlandShortcuts::handleMessage(const QByteArray &message) {
    const QList<QByteArray> words = message.split(' ');
    const QByteArray &name = words.constFirst();
    if (name == "history") {
        emit historyRequested();
    } else if (name == "paste" && words.size() == 2) {
        const int number = words.at(1).toInt();
        if (number >= 1 && number <= PasteShortcuts)
            emit pasteRequested(number - 1);
    } else if (name == "hold" && words.size() == 5) {
        emit keysHeld(areaIn(words));
    } else if (name == "release") {
        emit keysReleased();
    } else if (name == "pick" && words.size() == 6) {
        const int number = words.at(1).toInt();
        if (number >= 1 && number <= PasteShortcuts)
            emit copyPicked(number - 1, areaIn(words));
    } else if (name == "arrow" && words.size() == 2) {
        for (const Arrow &arrow : Arrows)
            if (words.at(1) == arrow.name)
                emit (this->*arrow.pressed)();
    } else if (name == "drag-start") {
        emit dragStarted();
    } else if (name == "drag-move") {
        emit dragMoved();
    } else if (name == "drag-cancel") {
        emit dragEnded();
    } else if (name == "drag-end" && words.size() == 5) {
        emit dragEnded();
        const QPoint from(words.at(1).toInt(), words.at(2).toInt());
        const QPoint to(words.at(3).toInt(), words.at(4).toInt());
        emit dragFinished(QRect(from, to).normalized(), true); // No keys are sent here, so it makes no difference.
    }
}

void HyprlandShortcuts::addShortcuts() {
    if (modifiers().isEmpty())
        return; // The keys are not known yet; setKeys() comes back here.
    // Two overlapping runs could finish in the wrong order and leave the old keys.
    if (m_adding) {
        m_addAgain = true;
        return;
    }
    m_adding = true;
    emit dragEnded(); // The new script knows nothing of a drag that is going on.
    Hyprctl::run(this, m_hyprctl, {"-j", "binds"}, [this](bool listed, const QByteArray &output) {
        const QStringList taken = takenKeys(output, modifiers(), historyKey());
        Hyprctl::run(this, m_hyprctl, {"eval", startScript(taken)}, [this, listed, taken](bool added, const QByteArray &) {
            m_added = m_added || added;
            finishAdding(listed && added, taken);
        });
    });
}

QString HyprlandShortcuts::startScript(const QStringList &taken) const {
    QString takenTable;
    for (const QString &key : taken)
        takenTable += QStringLiteral("[\"%1\"] = true, ").arg(key);
    return sessionScript()
         + QStringLiteral("\nclippie.start({ modifiers = { %1 }, history = \"%2\", taken = { %3}, every_drag = %4, terminals = { %5 }, pid = %6, "
                            "hold_ms = %7, pointer_slack = %8, pointer_check_ms = %9 })")
               .arg(quotedList(modifiers()), historyKey(), takenTable, copiesEveryDrag() ? "true" : "false",
                    quotedList(Hyprctl::terminalNames()), QString::number(QCoreApplication::applicationPid()),
                    QString::number(HoldMs), QString::number(HoldPointerSlack), QString::number(HoldPointerCheckMs));
}

void HyprlandShortcuts::finishAdding(bool added, const QStringList &taken) {
    if (added)
        m_arrowsCaught = Qt::Edges(); // How the script starts.
    const bool again = m_addAgain;
    finishRun();
    if (again)
        return;
    if (added)
        setTakenKeys(shortcutsIn(taken));
    else
        setProblem(QT_TR_NOOP("Clippie's shortcuts could not be set up."));
}

void HyprlandShortcuts::finishRun() {
    m_adding = false;
    if (std::exchange(m_addAgain, false))
        addShortcuts();
    else
        applyArrows();
}
