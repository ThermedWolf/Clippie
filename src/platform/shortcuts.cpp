#include "shortcuts.h"

#include "shortcut_keys.h"

QString Shortcuts::problem() const {
    if (!m_problem)
        return {};
    const QString sharePrefix = shareName(0).chopped(1);
    QStringList shown;
    for (const QString &key : m_taken) {
        if (key.startsWith(sharePrefix))
            shown << withKeys(m_shareModifiers, key.sliced(sharePrefix.size()));
        else
            shown << withKeys(m_modifiers, key == QLatin1String(DragKey) ? tr("drag") : keyLabel(key));
    }
    return shown.isEmpty() ? tr(m_problem) : tr(m_problem).arg(shown.join(QStringLiteral(", ")));
}

QString Shortcuts::withKeys(const QStringList &modifiers, const QString &key) const {
    QString held;
    for (const QString &modifier : modifiers)
        held += keyLabel(modifier) + u'+';
    return held + key;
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

void Shortcuts::setShareKeys(const QStringList &modifiers) {
    if (m_shareModifiers == modifiers)
        return;
    m_shareModifiers = modifiers;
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

int Shortcuts::digit(int qtKey, int scanCode) const {
    if (qtKey >= Qt::Key_1 && qtKey <= Qt::Key_9)
        return qtKey - Qt::Key_0;
#ifdef Q_OS_WIN
    constexpr int BeforeFirstDigit = 1;
#else
    constexpr int BeforeFirstDigit = 9;
#endif
    const int number = scanCode - BeforeFirstDigit;
    return number >= 1 && number <= PasteShortcuts ? number : 0;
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
