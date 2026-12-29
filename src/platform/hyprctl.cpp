#include "hyprctl.h"

#include <QProcess>
#include <QStandardPaths>

QString Hyprctl::executable() {
    if (qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"))
        return {};
    return QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
}

QString Hyprctl::socket(const QString &name) {
    return qEnvironmentVariable("XDG_RUNTIME_DIR") + u"/hypr/" + qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE") + u'/' + name;
}

const QStringList &Hyprctl::terminalNames() {
    static const QStringList names{"foot", "kitty", "alacritty", "ghostty", "wezterm", "konsole", "terminal", "xterm", "ptyxis"};
    return names;
}

void Hyprctl::run(QObject *context, const QString &executable, const QStringList &arguments,
                  const Finished &finished) {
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
    process->start(executable, arguments);
}
