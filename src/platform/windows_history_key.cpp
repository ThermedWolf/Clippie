#include "history_key.h"

#include <QFile>
#include <QSaveFile>
#include <openssl/rand.h>
#include <windows.h>
#include <wincrypt.h>

#include "history_cipher.h"

namespace {

using Transform = BOOL(WINAPI *)(DATA_BLOB *, DATA_BLOB *);

BOOL WINAPI protect(DATA_BLOB *in, DATA_BLOB *out) {
    return CryptProtectData(in, L"Clippie history key", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, out);
}

BOOL WINAPI unprotect(DATA_BLOB *in, DATA_BLOB *out) {
    return CryptUnprotectData(in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, out);
}

QByteArray transformed(QByteArray data, Transform transform) {
    DATA_BLOB in{DWORD(data.size()), reinterpret_cast<BYTE *>(data.data())};
    DATA_BLOB out{};
    if (!transform(&in, &out))
        return {};
    const QByteArray result(reinterpret_cast<const char *>(out.pbData), qsizetype(out.cbData));
    LocalFree(out.pbData);
    return result;
}

} // namespace

std::optional<QByteArray> historyKey(const QString &folder, bool mayCreate) {
    QFile saved(folder + QStringLiteral("/history.key"));
    if (saved.exists()) {
        // A key that cannot be read is never replaced: it may work again later.
        if (!saved.open(QIODevice::ReadOnly))
            return std::nullopt;
        const QByteArray key = transformed(saved.readAll(), unprotect);
        return key.size() == HistoryCipher::KeyLength ? std::optional(key) : std::nullopt;
    }
    if (!mayCreate)
        return std::nullopt;

    QByteArray key(HistoryCipher::KeyLength, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char *>(key.data()), int(key.size())) != 1)
        return std::nullopt;
    const QByteArray sealed = transformed(key, protect);
    QSaveFile file(saved.fileName());
    if (sealed.isEmpty() || !file.open(QIODevice::WriteOnly) || file.write(sealed) != sealed.size() || !file.commit())
        return std::nullopt;
    return key;
}
