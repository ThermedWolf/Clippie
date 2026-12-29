#pragma once

#include "shortcuts.h"

class GnomeShell;

// Clippie's global shortcuts on GNOME, through its extension.
class GnomeShortcuts : public Shortcuts {
    Q_OBJECT

public:
    explicit GnomeShortcuts(GnomeShell &shell, QObject *parent = nullptr);

protected:
    void applyKeys() override;
    void applyArrows() override;

private:
    void pressed(const QString &name, const QRect &target);
    void follow(const QString &event, const QString &detail, const QRect &area);

    GnomeShell &m_shell;
};
