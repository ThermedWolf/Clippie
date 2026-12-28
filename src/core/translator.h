#pragma once

#include <QHash>
#include <QTranslator>

// Translates the interface from the catalogs in src/i18n, which map each
// English text to its translation. English itself needs none.
class Translator : public QTranslator {
    Q_OBJECT

public:
    using QTranslator::QTranslator;

    // "nl", "en", or empty for the system language.
    void setLanguage(const QString &language);
    QString translate(const char *context, const char *source, const char *disambiguation, int n) const override;
    bool isEmpty() const override { return false; }

    static QString systemLanguage();

signals:
    void changed();

private:
    QString m_language;
    QHash<QString, QString> m_texts;
};
