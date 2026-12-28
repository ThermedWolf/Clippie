#pragma once

#include <QString>
#include <Qt>

// The edge of the screen a device has its bar on. Devices tell each other, only for
// the picture: nothing else may depend on what another device says. A phone tells where
// its edge handle is.
namespace BarSide {
// The name used in the settings, on the network and in the saved file.
QString nameOf(Qt::Edge side);
// The top for any other text, or none: an older Clippie always has its bar there.
Qt::Edge fromName(const QString &name);
} // namespace BarSide
