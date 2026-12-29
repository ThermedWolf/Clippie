#include "shortcuts.h"

#include "shortcut_keys.h"

QString Shortcuts::problem() const {
    if (!m_problem)
        return {};
    QString held;
    for (const QString &modifier : m_modifiers)
        held += keyLabel(modifier) + u'+';
    QStringList shown;
    for (const QString &key : m_taken)
        shown << held + (key == QLatin1String(DragKey) ? tr("drag") : keyLabel(key));
    return shown.isEmpty() ? tr(m_problem) : tr(m_problem).arg(shown.join(QStringLiteral(", ")));
}

void Shortcuts::setKeys(const QStringList &modifiers, const QString &historyKey, const QString &barKey) {
    if (m_modifiers == modifiers && m_historyKey == historyKey && m_barKey == barKey)
        return;
    m_modifiers = modifiers;
    m_historyKey = historyKey;
    m_barKey = barKey;
    applyKeys();
}

void Shortcuts::setCopiesEveryDrag(bool every) {
    if (m_copiesEveryDrag == every)
        return;
    m_copiesEveryDrag = every;
    if (!m_historyKey.isEmpty()) // Otherwise setKeys() still follows.
        applyKeys();
}

void Shortcuts::setCaughtArrows(Qt::Edges arrows) {
    if (m_caughtArrows == arrows)
        return;
    m_caughtArrows = arrows;
    applyArrows();
}

QString Shortcuts::keyLabel(const QString &key) const {
#ifdef Q_OS_WIN
    if (key == QLatin1String("SUPER"))
        return QStringLiteral("Win");
#endif
    if (key == QLatin1String("Space"))
        return tr("Space");
    if (!ShortcutKeys::canonical(key).isEmpty())
        return ShortcutKeys::label(key);
    return key.left(1) + key.mid(1).toLower();
}

QString Shortcuts::keyName(int qtKey) const {
    return ShortcutKeys::fromQt(qtKey);
}

void Shortcuts::setProblem(const char *problem, const QStringList &takenKeys) {
    m_problem = problem;
    m_taken = takenKeys;
    emit problemChanged();
}

void Shortcuts::setTakenKeys(const QStringList &takenKeys) {
    if (takenKeys.isEmpty())
        setProblem(nullptr);
    else
        setProblem(QT_TR_NOOP("Already used by another shortcut: %1"), takenKeys);
}
