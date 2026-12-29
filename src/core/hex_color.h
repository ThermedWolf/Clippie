#pragma once

#include <QString>

namespace HexColor {
// "#RRGGBB" in capitals, or empty when the text is not such a color.
QString normalized(const QString &text);
} // namespace HexColor
