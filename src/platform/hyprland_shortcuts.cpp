#include "hyprland_shortcuts.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <algorithm>

#include "hyprctl.h"

namespace {

constexpr int ControlAltMask = 4 | 8;
constexpr int FirstDigitKeycode = 10;
constexpr int PasteShortcuts = 9;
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
    return bind.value("key").toString();
}

bool isOurKey(const QString &key) {
    if (key == QLatin1String("mouse:272") || key.compare(QLatin1String("V"), Qt::CaseInsensitive) == 0)
        return true;
    return key.size() == 1 && key.at(0) >= u'1' && key.at(0) <= u'9';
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

QStringList HyprlandShortcuts::takenShortcuts(const QByteArray &bindsJson) {
    QStringList taken;
    const QJsonArray binds = QJsonDocument::fromJson(bindsJson).array();
    for (const auto &value : binds) {
        const QJsonObject bind = value.toObject();
        const QString key = keyOf(bind);
        // A binding inside a submap only applies while that submap is active.
        const bool alwaysActive = bind.value("submap").toString().isEmpty();
        const bool ours = bind.value("description").toString().startsWith(QLatin1String(OurDescription));
        if (ours || !alwaysActive || bind.value("modmask").toInt() != ControlAltMask || !isOurKey(key))
            continue;
        const QString shortcut = QStringLiteral("CTRL + ALT + ") + (key.size() == 1 ? key.toUpper() : key);
        if (!taken.contains(shortcut))
            taken << shortcut;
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
    Hyprctl::run(this, m_hyprctl, {"-j", "binds"}, [this](bool listed, const QByteArray &output) {
        const QStringList taken = takenShortcuts(output);
        QString takenTable;
        for (const QString &shortcut : taken)
            takenTable += QStringLiteral("[\"%1\"] = true, ").arg(shortcut);
        const QString script = sessionScript() + QStringLiteral("\nclippie.start({ %1})").arg(takenTable);

        Hyprctl::run(this, m_hyprctl, {"eval", script}, [this, listed, taken](bool added, const QByteArray &) {
            m_added = added;
            if (!listed || !added)
                setProblem(tr("Clippie's shortcuts could not be set up in Hyprland."));
            else if (!taken.isEmpty())
                setProblem(tr("Already used by another shortcut: %1").arg(taken.join(QStringLiteral(", "))));
            else
                setProblem({});
        });
    });
}

void HyprlandShortcuts::setProblem(const QString &problem) {
    if (m_problem == problem)
        return;
    m_problem = problem;
    emit problemChanged();
}
