#include "hyprland_shortcuts.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <algorithm>
#include <utility>

#include "hyprctl.h"

namespace {

constexpr int FirstDigitKeycode = 10;
constexpr int PasteShortcuts = 9;
constexpr auto DragKey = "mouse:272";
constexpr auto OurDescription = "Clippie: ";
constexpr auto MessagePrefix = "custom>>clippie:";
constexpr auto StopScript = "if clippie then clippie.stop() end";
constexpr int FirstReconnectMs = 1000;
constexpr int SlowestReconnectMs = 60000;

QString sessionScript() {
    QFile file(QStringLiteral(":/clippie/hyprland_session.lua"));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// The key part of a binding. Configs may name digits by keycode instead.
QString keyOf(const QJsonObject &bind) {
    const int digit = bind.value("keycode").toInt() - FirstDigitKeycode + 1;
    if (digit >= 1 && digit <= PasteShortcuts)
        return QString::number(digit);
    const QString key = bind.value("key").toString();
    return key.size() == 1 ? key.toUpper() : key;
}

bool isOurKey(const QString &key, const QString &historyKey) {
    if (key == QLatin1String(DragKey) || key == historyKey)
        return true;
    return key.size() == 1 && key.at(0) >= u'1' && key.at(0) <= u'9';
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

// "CTRL" and "V" as people write them: Ctrl+Alt+V.
QString shownShortcut(const QStringList &modifiers, const QString &key) {
    QString shown;
    for (const QString &modifier : modifiers)
        shown += modifier.at(0) + modifier.mid(1).toLower() + u'+';
    return shown + key;
}

} // namespace

HyprlandShortcuts::HyprlandShortcuts(const QString &hyprctl, const QString &eventSocket, QObject *parent)
    : QObject(parent), m_hyprctl(hyprctl), m_eventSocket(eventSocket) {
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

QString HyprlandShortcuts::problem() const {
    if (!m_problem)
        return {};
    QStringList shown;
    for (const QString &key : m_taken)
        shown << shownShortcut(m_modifiers, key == QLatin1String(DragKey) ? tr("drag") : key);
    return shown.isEmpty() ? tr(m_problem) : tr(m_problem).arg(shown.join(QStringLiteral(", ")));
}

void HyprlandShortcuts::setKeys(const QStringList &modifiers, const QString &historyKey) {
    if (m_modifiers == modifiers && m_historyKey == historyKey)
        return;
    m_modifiers = modifiers;
    m_historyKey = historyKey;
    if (m_events.state() == QLocalSocket::ConnectedState)
        addShortcuts();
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
        const bool sameShortcut = bind.value("modmask").toInt() == mask && isOurKey(key, historyKey);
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
        else if (event.startsWith("configreloaded>>"))
            addShortcuts(); // A reload drops every binding added at run time.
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
    } else if (name == "drag-start") {
        emit dragStarted();
    } else if (name == "drag-end" && words.size() == 5) {
        const QPoint from(words.at(1).toInt(), words.at(2).toInt());
        const QPoint to(words.at(3).toInt(), words.at(4).toInt());
        emit dragFinished(QRect(from, to).normalized());
    }
}

void HyprlandShortcuts::addShortcuts() {
    if (m_modifiers.isEmpty())
        return; // The keys are not known yet; setKeys() comes back here.
    // Two overlapping runs could finish in the wrong order and leave the old keys.
    if (m_adding) {
        m_addAgain = true;
        return;
    }
    m_adding = true;
    Hyprctl::run(this, m_hyprctl, {"-j", "binds"}, [this](bool listed, const QByteArray &output) {
        const QStringList taken = takenKeys(output, m_modifiers, m_historyKey);
        Hyprctl::run(this, m_hyprctl, {"eval", startScript(taken)}, [this, listed, taken](bool added, const QByteArray &) {
            m_added = m_added || added;
            if (!listed || !added)
                finishAdding(QT_TR_NOOP("Clippie's shortcuts could not be set up in Hyprland."));
            else if (!taken.isEmpty())
                finishAdding(QT_TR_NOOP("Already used by another shortcut: %1"), taken);
            else
                finishAdding(nullptr);
        });
    });
}

QString HyprlandShortcuts::startScript(const QStringList &taken) const {
    QString takenTable;
    for (const QString &key : taken)
        takenTable += QStringLiteral("[\"%1\"] = true, ").arg(key);
    return sessionScript() + QStringLiteral("\nclippie.start({ modifiers = { %1 }, history = \"%2\", taken = { %3} })")
                                 .arg(quotedList(m_modifiers), m_historyKey, takenTable);
}

void HyprlandShortcuts::finishAdding(const char *problem, const QStringList &taken) {
    m_adding = false;
    if (std::exchange(m_addAgain, false)) {
        addShortcuts();
        return;
    }
    m_problem = problem;
    m_taken = taken;
    emit problemChanged();
}
