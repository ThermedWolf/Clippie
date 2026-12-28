#include "shortcuts.h"

QString Shortcuts::problem() const {
    if (!m_problem)
        return {};
    QString held;
    for (const QString &modifier : m_modifiers)
        held += keyLabel(modifier) + u'+';
    QStringList shown;
    for (const QString &key : m_taken)
        shown << held + (key == QLatin1String(DragKey) ? tr("drag") : key);
    return shown.isEmpty() ? tr(m_problem) : tr(m_problem).arg(shown.join(QStringLiteral(", ")));
}

void Shortcuts::setKeys(const QStringList &modifiers, const QString &historyKey) {
    if (m_modifiers == modifiers && m_historyKey == historyKey)
        return;
    m_modifiers = modifiers;
    m_historyKey = historyKey;
    applyKeys();
}

void Shortcuts::setCopiesEveryDrag(bool every) {
    if (m_copiesEveryDrag == every)
        return;
    m_copiesEveryDrag = every;
    if (!m_historyKey.isEmpty()) // Otherwise setKeys() still follows.
        applyKeys();
}

void Shortcuts::setCatchesArrows(bool catches) {
    if (m_catchesArrows == catches)
        return;
    m_catchesArrows = catches;
    applyArrows();
}

QString Shortcuts::keyLabel(const QString &modifier) const {
#ifdef Q_OS_WIN
    if (modifier == QLatin1String("SUPER"))
        return QStringLiteral("Win");
#endif
    return modifier.left(1) + modifier.mid(1).toLower();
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
