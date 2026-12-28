#pragma once

#include <QByteArray>
#include <QObject>
#include <QStringList>
#include <functional>

namespace Hyprctl {

using Finished = std::function<void(bool succeeded, const QByteArray &output)>;

// The hyprctl of the running Hyprland session, or empty outside one.
QString executable();

// Parts of the names terminals go by, in lower case.
const QStringList &terminalNames();

// Runs hyprctl without blocking. `finished` is dropped if `context` is destroyed first.
void run(QObject *context, const QString &executable, const QStringList &arguments, const Finished &finished);

} // namespace Hyprctl
