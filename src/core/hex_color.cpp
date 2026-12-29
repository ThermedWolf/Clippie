#include "hex_color.h"

#include <QRegularExpression>

QString HexColor::normalized(const QString &text) {
    static const QRegularExpression hex(QStringLiteral("\\A#[0-9a-fA-F]{6}\\z"));
    return hex.match(text).hasMatch() ? text.toUpper() : QString();
}
