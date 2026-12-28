#include "hyprland_shortcuts.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <algorithm>
#include <functional>

namespace {

constexpr int ControlAltMask = 4 | 8;
constexpr auto HistoryKey = "V";
constexpr auto HistoryDescription = "Clippie: clipboard history";
constexpr auto HistoryEvent = "custom>>clippie:history";
constexpr auto BindScript = R"(hl.bind("CTRL + ALT + V", hl.dsp.event("clippie:history"), )"
                            R"({ description = "Clippie: clipboard history" }))";
constexpr auto UnbindScript = R"(hl.unbind("CTRL + ALT + V"))";
constexpr int FirstReconnectMs = 1000;
constexpr int SlowestReconnectMs = 60000;

using Finished = std::function<void(bool succeeded, const QByteArray &output)>;

void runHyprctl(QObject *context, const QString &hyprctl, const QStringList &arguments, const Finished &finished) {
    auto *process = new QProcess(context);
    QObject::connect(process, &QProcess::finished, context, [=](int code, QProcess::ExitStatus status) {
        finished(code == 0 && status == QProcess::NormalExit, process->readAllStandardOutput());
        process->deleteLater();
    });
    QObject::connect(process, &QProcess::errorOccurred, context, [=](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        finished(false, {});
        process->deleteLater();
    });
    process->start(hyprctl, arguments);
}

} // namespace

HyprlandShortcuts::HyprlandShortcuts(const QString &hyprctl, const QString &eventSocket, QObject *parent)
    : QObject(parent), m_hyprctl(hyprctl), m_eventSocket(eventSocket) {
    const QString session = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (m_hyprctl.isEmpty() && !session.isEmpty()) {
        m_hyprctl = QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
        m_eventSocket = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/" + session + "/.socket2.sock";
    }
    if (m_hyprctl.isEmpty())
        return;

    connect(&m_events, &QLocalSocket::readyRead, this, &HyprlandShortcuts::readEvents);
    connect(&m_events, &QLocalSocket::connected, this, [this] {
        m_reconnect.setInterval(FirstReconnectMs);
        checkBinding();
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
    // Leaves no dead shortcut behind once Clippie is gone.
    if (m_bound)
        QProcess::startDetached(m_hyprctl, {QStringLiteral("eval"), QString::fromLatin1(UnbindScript)});
}

HyprlandShortcuts::Owner HyprlandShortcuts::historyShortcutOwner(const QByteArray &bindsJson) {
    const QJsonArray binds = QJsonDocument::fromJson(bindsJson).array();
    Owner owner = Owner::Nobody;
    for (const auto &value : binds) {
        const QJsonObject bind = value.toObject();
        const bool sameKey = bind.value("key").toString().compare(QLatin1String(HistoryKey), Qt::CaseInsensitive) == 0;
        // A binding inside a submap only applies while that submap is active.
        const bool alwaysActive = bind.value("submap").toString().isEmpty();
        if (!sameKey || !alwaysActive || bind.value("modmask").toInt() != ControlAltMask)
            continue;
        if (bind.value("description").toString() != QLatin1String(HistoryDescription))
            return Owner::SomeoneElse;
        owner = Owner::Clippie;
    }
    return owner;
}

void HyprlandShortcuts::readEvents() {
    while (m_events.canReadLine()) {
        const QByteArray event = m_events.readLine().trimmed();
        if (event == HistoryEvent)
            emit historyRequested();
        else if (event.startsWith("configreloaded>>"))
            checkBinding(); // A reload drops every binding added at run time.
    }
}

void HyprlandShortcuts::checkBinding() {
    runHyprctl(this, m_hyprctl, {"-j", "binds"}, [this](bool succeeded, const QByteArray &output) {
        const Owner owner = historyShortcutOwner(output);
        m_bound = succeeded && owner == Owner::Clippie;
        if (!succeeded)
            setProblem(tr("Ctrl+Alt+V could not be set up in Hyprland."));
        else if (owner == Owner::SomeoneElse)
            setProblem(tr("Ctrl+Alt+V is already used by another Hyprland shortcut."));
        else if (owner == Owner::Nobody)
            addBinding();
        else
            setProblem({});
    });
}

void HyprlandShortcuts::addBinding() {
    runHyprctl(this, m_hyprctl, {"eval", QString::fromLatin1(BindScript)}, [this](bool succeeded, const QByteArray &) {
        m_bound = succeeded;
        setProblem(succeeded ? QString() : tr("Ctrl+Alt+V could not be set up in Hyprland."));
    });
}

void HyprlandShortcuts::setProblem(const QString &problem) {
    if (m_problem == problem)
        return;
    m_problem = problem;
    emit problemChanged();
}
