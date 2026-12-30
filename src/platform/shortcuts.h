#pragma once

#include <QObject>
#include <QRect>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

// Clippie's global shortcuts: one key for the bar, one for the history, 1 to 9 to
// paste, and dragging to copy, all with the same keys held. Holding only those keys
// asks what they can do. With other keys held, 1 to 9 share a copy with a friend's device.
// Each desktop has its own subclass. A shortcut something else already uses is left alone and reported.
class Shortcuts : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

public:
    static constexpr int PasteShortcuts = 9;
    // Stands for the left mouse button in a list of taken keys.
    static constexpr auto DragKey = "mouse:272";
    // How long the keys are held before keysHeld(). Moving the pointer further than
    // the slack means the user is about to drag, so it ends the hold.
    static constexpr int HoldMs = 250;
    static constexpr int HoldPointerSlack = 4;
    static constexpr int HoldPointerCheckMs = 100;

    using QObject::QObject;

    QString problem() const;
    // Adds the shortcuts, or replaces them when the keys changed.
    void setKeys(const QStringList &modifiers, const QString &historyKey, const QString &barKey);
    // Whether dragging over text copies it without the keys held, too.
    void setCopiesEveryDrag(bool every);
    // Reports these arrow keys instead of leaving them to the app that has the
    // keyboard. Only for as long as the hovered bar can use them. Each is named by
    // the edge it points to.
    void setCaughtArrows(Qt::Edges arrows);
    // Whether pasteRequested() aims at the text cursor or input field instead of the
    // whole window, on desktops where apps tell where that is.
    void setAimsAtField(bool aims) { m_aimsAtField = aims; }
    // The keys that share with 1 to 9, or none to leave those to other apps.
    void setShareKeys(const QStringList &modifiers);
    // How a digit for sharing is listed among the taken keys.
    Q_INVOKABLE static QString shareName(int number) { return QStringLiteral("share %1").arg(number); }
    // What a key is called on the user's keyboard: a modifier such as "CTRL", or one
    // of the ShortcutKeys.
    Q_INVOKABLE QString keyLabel(const QString &key) const;
    // The name of a pressed key, or empty when it cannot open the history or the bar.
    Q_INVOKABLE QString keyName(int qtKey) const;
    // The digit from 1 to 9 on a pressed key, also when Shift makes another character of it, or 0.
    Q_INVOKABLE int digit(int qtKey, int scanCode) const;
    // Whether something else uses this key: the one for the bar or the history, a digit, a shareName() or DragKey.
    Q_INVOKABLE bool isTaken(const QString &key) const { return m_taken.contains(key); }
    Q_INVOKABLE bool canDrag() const { return !isTaken(QString::fromLatin1(DragKey)); }

signals:
    void problemChanged();
    void barRequested();
    void historyRequested();
    // The text goes to the middle of `target`, on the desktop: a window, or the place in
    // it where the user types. It is empty when there is none.
    void pasteRequested(int index, const QRect &target);
    // The copy to share, or while the devices show: the one to send it to.
    void shareRequested(int index);
    // The keys have been held for a while without anything else. `target` is the
    // window the user works in, on the desktop, or empty when there is none.
    void keysHeld(const QRect &target);
    // The keys that share are down. This comes at once, and moving the pointer does not end it.
    void shareKeysHeld(const QRect &target);
    // After keysHeld() or shareKeysHeld(): they were let go, or for the first the pointer moved.
    void keysReleased();
    void leftPressed();
    void rightPressed();
    void upPressed();
    void downPressed();
    // The button went down. It may still turn out to be a click.
    void dragStarted();
    // The pointer has moved far enough for a drag, so letting go copies the selection.
    void dragMoved();
    // The button was let go, whether or not dragFinished() follows.
    void dragEnded();
    // `area` is where on the desktop the user dragged. `keysHeld` is whether that
    // was with the shortcut keys, so surely meant as a copy.
    void dragFinished(const QRect &area, bool keysHeld);

protected:
    virtual void applyKeys() = 0;
    virtual void applyArrows() {}
    const QStringList &modifiers() const { return m_modifiers; }
    const QStringList &shareModifiers() const { return m_shareModifiers; }
    const QString &historyKey() const { return m_historyKey; }
    const QString &barKey() const { return m_barKey; }
    bool copiesEveryDrag() const { return m_copiesEveryDrag; }
    Qt::Edges caughtArrows() const { return m_caughtArrows; }
    bool aimsAtField() const { return m_aimsAtField; }
    // `problem` is English text marked with QT_TR_NOOP, or null for none. Taken
    // keys take the place of its %1.
    void setProblem(const char *problem, const QStringList &takenKeys = {});
    void setTakenKeys(const QStringList &takenKeys);

private:
    QString withKeys(const QStringList &modifiers, const QString &key) const;

    QStringList m_modifiers;
    QStringList m_shareModifiers;
    QString m_historyKey;
    QString m_barKey;
    bool m_copiesEveryDrag = false;
    Qt::Edges m_caughtArrows;
    bool m_aimsAtField = false;
    // Kept in English and translated when shown, so it follows a language switch.
    const char *m_problem = nullptr;
    QStringList m_taken;
};
