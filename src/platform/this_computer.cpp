#include "this_computer.h"

#include <algorithm>
#include <iterator>

#ifdef Q_OS_WIN
#include <windows.h>
// After windows.h, which it needs.
#include <powrprof.h>
#else
#include <QFile>
#endif

namespace ThisComputer {

DeviceKind::Kind kindFromChassis(const QByteArray &type) {
    // Portable, laptop, notebook, sub notebook, tablet, convertible and detachable.
    constexpr int Portables[]{8, 9, 10, 14, 30, 31, 32};
    const bool portable = std::find(std::begin(Portables), std::end(Portables), type.trimmed().toInt()) != std::end(Portables);
    return portable ? DeviceKind::Laptop : DeviceKind::Desktop;
}

DeviceKind::Kind kind() {
#ifdef Q_OS_WIN
    const POWER_PLATFORM_ROLE role = PowerDeterminePlatformRoleEx(POWER_PLATFORM_ROLE_V2);
    return role == PlatformRoleMobile || role == PlatformRoleSlate ? DeviceKind::Laptop : DeviceKind::Desktop;
#else
    QFile chassis(QStringLiteral("/sys/class/dmi/id/chassis_type"));
    return kindFromChassis(chassis.open(QIODevice::ReadOnly) ? chassis.readAll() : QByteArray());
#endif
}

} // namespace ThisComputer
