#pragma once

#include <QColor>
#include <QObject>

class QDBusVariant;

// The accent color and the light or dark mode the user picked in GNOME, asked and
// followed through the desktop portal.
class GnomeColors : public QObject {
    Q_OBJECT

public:
    explicit GnomeColors(QObject *parent = nullptr);

    // Asks for both, and gives them with changed().
    void follow();

signals:
    void changed(bool light, const QColor &accent);

private slots:
    void settingChanged(const QString &group, const QString &name, const QDBusVariant &value);

private:
    void ask(const QString &name);

    bool m_light = true;
    QColor m_accent{0x35, 0x84, 0xE4}; // GNOME's own blue.
};
