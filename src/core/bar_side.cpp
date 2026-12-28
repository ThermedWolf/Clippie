#include "bar_side.h"

namespace BarSide {

QString nameOf(Qt::Edge side) {
    switch (side) {
    case Qt::LeftEdge:
        return QStringLiteral("left");
    case Qt::RightEdge:
        return QStringLiteral("right");
    case Qt::BottomEdge:
        return QStringLiteral("bottom");
    case Qt::TopEdge:
        break;
    }
    return QStringLiteral("top");
}

Qt::Edge fromName(const QString &name) {
    for (const Qt::Edge side : {Qt::LeftEdge, Qt::RightEdge, Qt::BottomEdge})
        if (name == nameOf(side))
            return side;
    return Qt::TopEdge;
}

} // namespace BarSide
