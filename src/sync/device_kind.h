#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

// What a device looks like, for its picture in the settings. A device says this
// about itself, so nothing else may depend on it.
namespace DeviceKind {
Q_NAMESPACE
QML_ELEMENT

enum Kind { Unknown, Desktop, Laptop, Phone };
Q_ENUM_NS(Kind)

// The name used on the network and in the saved file; empty for Unknown.
QString nameOf(Kind kind);
// Unknown for any other text, such as that of a newer Clippie.
Kind fromName(const QString &name);
} // namespace DeviceKind
