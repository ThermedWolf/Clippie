#include "device_kind.h"

namespace DeviceKind {

QString nameOf(Kind kind) {
    switch (kind) {
    case Desktop:
        return QStringLiteral("desktop");
    case Laptop:
        return QStringLiteral("laptop");
    case Phone:
        return QStringLiteral("phone");
    case Unknown:
        break;
    }
    return {};
}

Kind fromName(const QString &name) {
    for (const Kind kind : {Desktop, Laptop, Phone})
        if (name == nameOf(kind))
            return kind;
    return Unknown;
}

} // namespace DeviceKind
