#include "private_file.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

bool createPrivateFile(const QString &path) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    constexpr auto ownerOnly = QFile::ReadOwner | QFile::WriteOwner;
    QFile file(path);
    if (!file.exists() && !file.open(QIODevice::NewOnly | QIODevice::WriteOnly, ownerOnly))
        return false;
    return file.setPermissions(ownerOnly);
}
