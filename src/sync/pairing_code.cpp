#include "pairing_code.h"

#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QtEndian>
#include <array>

namespace PairingCode {

QByteArray randomNumber() {
    std::array<quint32, 8> words;
    QRandomGenerator::system()->fillRange(words.data(), qsizetype(words.size()));
    static_assert(sizeof words == NumberSize);
    return QByteArray(reinterpret_cast<const char *>(words.data()), sizeof words);
}

QByteArray commitment(const QByteArray &number) {
    return QCryptographicHash::hash("clippie commitment:" + number, QCryptographicHash::Sha256);
}

QString codeFor(const Side &asking, const Side &asked) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    // The ids and numbers have a fixed length, so they cannot run into each other.
    for (const Side &side : {asking, asked}) {
        hash.addData(side.id.toLatin1());
        hash.addData(side.number);
    }
    const quint64 value = qFromBigEndian<quint64>(hash.result().constData()) % 1000000;
    const QString digits = QStringLiteral("%1").arg(value, 6, 10, QLatin1Char('0'));
    return digits.left(3) + u' ' + digits.mid(3);
}

} // namespace PairingCode
