#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>
#include <QVersionNumber>
#include <optional>

// A published version of Clippie, with the file that installs it on this system.
struct Release {
    QVersionNumber version;
    QUrl file;
    qint64 size = 0;
    QByteArray sha256;

    // Reads what GitHub tells about a release. Nothing while it has no file whose name
    // ends in `suffix`, as when the files are still being built.
    static std::optional<Release> fromGitHub(const QByteArray &json, const QString &suffix);
};
