#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

#include "history_store.h"

// Passwords and other private copies, newest first. They exist only in the memory
// of this process, so they are gone once Clippie ends, however it ends.
class PrivateCopies {
public:
    static constexpr int MaxCopies = 50;

    // Copying a text again moves it to the front.
    void add(const QString &text, const QDateTime &copiedAt);
    // Copies made after `cutoff`; an invalid cutoff means all of them.
    QList<ClipSummary> recent(const QDateTime &cutoff) const;
    QString text(const QString &id) const;
    void removeUntil(const QDateTime &cutoff);
    void clear() { m_copies.clear(); }
    QDateTime newestCopy() const { return m_copies.isEmpty() ? QDateTime() : m_copies.constFirst().copiedAt; }

private:
    struct Copy {
        QString id;
        QString text;
        QDateTime copiedAt;
    };
    QList<Copy> m_copies;
};
