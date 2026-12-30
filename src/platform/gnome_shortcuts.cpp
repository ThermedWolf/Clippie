#include "gnome_shortcuts.h"

#include <QHash>

#include "gnome_shell.h"
#include "shortcut_keys.h"

namespace {

QStringList gnomeModifiers(const QStringList &modifiers) {
    static const QHash<QString, QString> names{{"CTRL", "Control"}, {"ALT", "Alt"}, {"SHIFT", "Shift"}, {"SUPER", "Super"}};
    QStringList held;
    for (const QString &modifier : modifiers)
        held << names.value(modifier);
    return held;
}

} // namespace

GnomeShortcuts::GnomeShortcuts(GnomeShell &shell, QObject *parent) : Shortcuts(parent), m_shell(shell) {
    connect(&shell, &GnomeShell::started, this, &GnomeShortcuts::setTakenKeys);
    connect(&shell, &GnomeShell::loginNeeded, this,
            [this] { setProblem(QT_TR_NOOP("Log out and in again to finish setting up Clippie.")); });
    connect(&shell, &GnomeShell::failed, this, [this] { setProblem(QT_TR_NOOP("Clippie's shortcuts could not be set up.")); });
    connect(&shell, &GnomeShell::unsupported, this,
            [this] { setProblem(QT_TR_NOOP("Clippie does not support this version of GNOME yet. Look for an update.")); });
    connect(&shell, &GnomeShell::turnedOffByUser, this,
            [this] { setProblem(QT_TR_NOOP("Clippie's extension is turned off. Turn it on in the Extensions app.")); });
    connect(&shell, &GnomeShell::stopped, this, [this] {
        emit keysReleased();
        emit dragEnded();
    });
    connect(&shell, &GnomeShell::shortcutPressed, this, &GnomeShortcuts::pressed);
    connect(&shell, &GnomeShell::keysEvent, this, &GnomeShortcuts::follow);
    connect(&shell, &GnomeShell::arrowPressed, this, [this](Qt::Edge direction) {
        switch (direction) {
        case Qt::LeftEdge:
            emit leftPressed();
            break;
        case Qt::RightEdge:
            emit rightPressed();
            break;
        case Qt::TopEdge:
            emit upPressed();
            break;
        case Qt::BottomEdge:
            emit downPressed();
            break;
        }
    });
}

void GnomeShortcuts::applyKeys() {
    // By place on the keyboard: with Shift held, the "1" key no longer types a 1.
    QMap<QString, QString> keys{{historyKey(), ShortcutKeys::gnomeKey(historyKey())}, {barKey(), ShortcutKeys::gnomeKey(barKey())}};
    for (int number = 1; number <= PasteShortcuts; ++number)
        keys.insert(QString::number(number), ShortcutKeys::gnomeDigit(number));
    QMap<QString, QString> shareKeys;
    for (int number = 1; !shareModifiers().isEmpty() && number <= PasteShortcuts; ++number)
        shareKeys.insert(shareName(number), ShortcutKeys::gnomeDigit(number));
    // The extension starts again, and forgets held keys and a drag that is going on.
    emit keysReleased();
    emit dragEnded();
    m_shell.start({{"modifiers", gnomeModifiers(modifiers())},
                   {"shareModifiers", gnomeModifiers(shareModifiers())},
                   {"shareShortcuts", QVariant::fromValue(shareKeys)},
                   {"shortcuts", QVariant::fromValue(keys)},
                   {"everyDrag", copiesEveryDrag()},
                   {"holdMs", HoldMs},
                   {"pointerSlack", HoldPointerSlack}});
}

void GnomeShortcuts::applyArrows() {
    m_shell.catchArrows(caughtArrows());
}

void GnomeShortcuts::pressed(const QString &name, const QRect &target) {
    for (int shared = 1; shared <= PasteShortcuts; ++shared)
        if (name == shareName(shared))
            emit shareRequested(shared - 1);
    const int number = name.toInt();
    if (number >= 1 && number <= PasteShortcuts)
        emit pasteRequested(number - 1, target);
    else if (name == historyKey())
        emit historyRequested();
    else if (name == barKey())
        emit barRequested();
}

void GnomeShortcuts::follow(const QString &event, const QString &detail, const QRect &area) {
    if (event == QLatin1String("hold")) {
        emit keysHeld(area);
    } else if (event == QLatin1String("share-hold")) {
        emit shareKeysHeld(area);
    } else if (event == QLatin1String("release")) {
        emit keysReleased();
    } else if (event == QLatin1String("drag-start")) {
        emit dragStarted();
    } else if (event == QLatin1String("drag-move")) {
        emit dragMoved();
    } else if (event == QLatin1String("drag-cancel")) {
        emit dragEnded();
    } else if (event == QLatin1String("drag-end")) {
        emit dragEnded();
        emit dragFinished(area, detail == QLatin1String("keys"));
    }
}
