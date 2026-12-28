#pragma once

#include <QByteArray>

#include "device_kind.h"

// What kind of computer Clippie runs on.
namespace ThisComputer {
DeviceKind::Kind kind();
// From the number that Linux gives for the case of a computer (SMBIOS chassis type).
DeviceKind::Kind kindFromChassis(const QByteArray &type);
} // namespace ThisComputer
