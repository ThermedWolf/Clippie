#include "release.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

// Tags look like v0.5.0. Anything else is not a version to offer.
QVersionNumber versionOf(const QString &tag) {
    qsizetype end = 0;
    const QVersionNumber version = QVersionNumber::fromString(QStringView(tag).mid(1), &end);
    return tag.startsWith(u'v') && end == tag.size() - 1 ? version : QVersionNumber();
}

QByteArray sha256Of(const QString &digest) {
    constexpr QLatin1StringView start("sha256:");
    return digest.startsWith(start) ? QByteArray::fromHex(digest.sliced(start.size()).toLatin1()) : QByteArray();
}

} // namespace

std::optional<Release> Release::fromGitHub(const QByteArray &json, const QString &suffix) {
    constexpr int Sha256Length = 32;
    const QJsonObject answer = QJsonDocument::fromJson(json).object();
    const QVersionNumber version = versionOf(answer.value("tag_name").toString());
    if (version.isNull())
        return std::nullopt;
    const QJsonArray files = answer.value("assets").toArray();
    for (const QJsonValue &value : files) {
        const QJsonObject file = value.toObject();
        const Release release{.version = version,
                              .file = QUrl(file.value("browser_download_url").toString()),
                              .size = file.value("size").toInteger(),
                              .sha256 = sha256Of(file.value("digest").toString())};
        if (file.value("name").toString().endsWith(suffix) && release.file.isValid() && release.size > 0
            && release.sha256.size() == Sha256Length)
            return release;
    }
    return std::nullopt;
}
