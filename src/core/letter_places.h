#pragma once

#include <QList>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

// One letter of a text that flies, and about where it starts.
struct FlyingLetter {
    Q_GADGET
    QML_VALUE_TYPE(flyingLetter)
    Q_PROPERTY(QString text MEMBER text)
    // The middle of the letter.
    Q_PROPERTY(QPointF place MEMBER place)
    Q_PROPERTY(int fontSize MEMBER fontSize)

public:
    bool operator==(const FlyingLetter &) const = default;

    QString text;
    QPointF place;
    int fontSize = 0;
};

// Guesses where the letters of a text are on the screen. Apps tell only what was
// selected and not where, so this lays the text out again over the dragged area.
class LetterPlaces : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    // The letters of `text`, without its spaces, spread over `area`. Of a long text
    // that is `most` of them, evenly taken from all of it.
    Q_INVOKABLE static QList<FlyingLetter> over(const QString &text, const QRectF &area, int most);
    // The same letters, all starting at one place.
    Q_INVOKABLE static QList<FlyingLetter> at(const QString &text, const QPointF &place, int most);
};
