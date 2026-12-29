// Before Qt: GLib's headers use `signals` as a name.
#include <libsecret/secret.h>

#include "history_key.h"

#include <openssl/rand.h>

#include "history_cipher.h"

namespace {

const SecretSchema *schema() {
    static const SecretSchema keySchema{"io.github.thermedwolf.clippie", SECRET_SCHEMA_NONE,
                                        {{"purpose", SECRET_SCHEMA_ATTRIBUTE_STRING}}};
    return &keySchema;
}

void warn(const char *action, GError *error) {
    qWarning("history: could not %s the key in the keyring: %s", action, error->message);
    g_error_free(error);
}

} // namespace

std::optional<QByteArray> historyKey(const QString &, bool mayCreate) {
    GError *error = nullptr;
    char *found = secret_password_lookup_sync(schema(), nullptr, &error, "purpose", "history", nullptr);
    if (error) {
        warn("read", error);
        return std::nullopt;
    }
    if (found) {
        const QByteArray key = QByteArray::fromBase64(found);
        secret_password_free(found);
        return key.size() == HistoryCipher::KeyLength ? std::optional(key) : std::nullopt;
    }
    if (!mayCreate)
        return std::nullopt;

    QByteArray key(HistoryCipher::KeyLength, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char *>(key.data()), int(key.size())) != 1)
        return std::nullopt;
    secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, "Clippie history key",
                               key.toBase64().constData(), nullptr, &error, "purpose", "history", nullptr);
    if (error) {
        warn("save", error);
        return std::nullopt;
    }
    return key;
}
