#pragma once

#include <QByteArray>
#include <QString>

// The six digits both devices show while pairing. Someone in between, posing as
// each device to the other, makes the two differ.
//
// Both sides add a random number. The asking device first sends only a hash of
// its number, so nobody can pick numbers afterwards that make the codes match.
namespace PairingCode {

constexpr qsizetype NumberSize = 32;

QByteArray randomNumber();
QByteArray commitment(const QByteArray &number);

struct Side {
    QString id;
    QByteArray number;
};
QString codeFor(const Side &asking, const Side &asked);

} // namespace PairingCode
