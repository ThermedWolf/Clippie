#include "private_copies.h"

#include <QUuid>

void PrivateCopies::add(const QString &text, const QDateTime &copiedAt) {
    m_copies.removeIf([&](const Copy &copy) { return copy.text == text; });
    m_copies.prepend({QUuid::createUuidV7().toString(QUuid::WithoutBraces), text, copiedAt});
    if (m_copies.size() > MaxCopies)
        m_copies.removeLast();
}

QList<ClipSummary> PrivateCopies::recent(const QDateTime &cutoff) const {
    QList<ClipSummary> clips;
    for (const Copy &copy : m_copies) {
        if (cutoff.isValid() && copy.copiedAt <= cutoff)
            break;
        // No preview: whoever shows the history never gets the text itself.
        clips.append({.id = copy.id,
                      .preview = {},
                      .copiedAt = copy.copiedAt,
                      .isPrivate = true,
                      .privateLength = int(copy.text.toUcs4().size())});
    }
    return clips;
}

QString PrivateCopies::text(const QString &id) const {
    for (const Copy &copy : m_copies)
        if (copy.id == id)
            return copy.text;
    return {};
}

void PrivateCopies::removeUntil(const QDateTime &cutoff) {
    m_copies.removeIf([&](const Copy &copy) { return copy.copiedAt <= cutoff; });
}
