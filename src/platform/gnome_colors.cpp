#include "gnome_colors.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

namespace {

constexpr auto Service = "org.freedesktop.portal.Desktop";
constexpr auto Path = "/org/freedesktop/portal/desktop";
constexpr auto Interface = "org.freedesktop.portal.Settings";
constexpr auto Group = "org.freedesktop.appearance";
constexpr auto SchemeName = "color-scheme";
constexpr auto AccentName = "accent-color";
constexpr uint PrefersDark = 1;

// Three parts from 0 to 1. Anything else means there is no accent color.
QColor colorIn(const QVariant &value) {
    if (!value.canConvert<QDBusArgument>())
        return {};
    const auto argument = value.value<QDBusArgument>();
    if (argument.currentSignature() != QLatin1String("(ddd)"))
        return {};
    double red = -1, green = -1, blue = -1;
    argument.beginStructure();
    argument >> red >> green >> blue;
    argument.endStructure();
    const auto valid = [](double part) { return part >= 0 && part <= 1; };
    return valid(red) && valid(green) && valid(blue) ? QColor::fromRgbF(float(red), float(green), float(blue)) : QColor();
}

} // namespace

GnomeColors::GnomeColors(QObject *parent) : QObject(parent) {}

void GnomeColors::follow() {
    QDBusConnection::sessionBus().connect(QLatin1String(Service), QLatin1String(Path), QLatin1String(Interface),
                                          QStringLiteral("SettingChanged"), this,
                                          SLOT(settingChanged(QString, QString, QDBusVariant)));
    emit changed(m_light, m_accent);
    ask(QLatin1String(SchemeName));
    ask(QLatin1String(AccentName));
}

void GnomeColors::ask(const QString &name) {
    auto message = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path), QLatin1String(Interface), QStringLiteral("ReadOne"));
    message.setArguments({QLatin1String(Group), name});
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, name] {
        const QDBusPendingReply<QDBusVariant> reply = *watcher;
        watcher->deleteLater();
        if (!reply.isError())
            settingChanged(QLatin1String(Group), name, reply.value());
    });
}

void GnomeColors::settingChanged(const QString &group, const QString &name, const QDBusVariant &value) {
    if (group != QLatin1String(Group))
        return;
    if (name == QLatin1String(SchemeName))
        m_light = value.variant().toUInt() != PrefersDark;
    else if (const QColor accent = name == QLatin1String(AccentName) ? colorIn(value.variant()) : QColor(); accent.isValid())
        m_accent = accent;
    else
        return;
    emit changed(m_light, m_accent);
}
