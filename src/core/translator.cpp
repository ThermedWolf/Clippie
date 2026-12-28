#include "translator.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>

QString Translator::systemLanguage() {
    // Omarchy keeps the language picked in its menu here, separate from the locale.
    QFile omarchy(QDir::homePath() + QStringLiteral("/.config/omarchy/language"));
    const QString language = omarchy.open(QIODevice::ReadOnly) ? QString::fromUtf8(omarchy.readAll()).trimmed()
                                                               : QLocale::system().uiLanguages().value(0);
    return language.startsWith(QLatin1String("nl")) ? QStringLiteral("nl") : QStringLiteral("en");
}

void Translator::setLanguage(const QString &language) {
    const QString resolved = language.isEmpty() ? systemLanguage() : language;
    if (m_language == resolved)
        return;
    m_language = resolved;
    m_texts.clear();
    QFile catalog(QStringLiteral(":/clippie/i18n/%1.json").arg(resolved));
    if (catalog.open(QIODevice::ReadOnly)) {
        const QJsonObject texts = QJsonDocument::fromJson(catalog.readAll()).object();
        for (auto it = texts.begin(); it != texts.end(); ++it)
            m_texts.insert(it.key(), it.value().toString());
    }
    emit changed();
}

QString Translator::translate(const char *, const char *source, const char *, int) const {
    return m_texts.value(QString::fromUtf8(source)); // A null result keeps the English text.
}
