#include "history_cipher.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <memory>
#include <openssl/evp.h>
#include <openssl/rand.h>

namespace {

constexpr int NonceLength = 12;
constexpr int TagLength = 16;

using Context = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;

const unsigned char *bytes(const QByteArray &data) {
    return reinterpret_cast<const unsigned char *>(data.constData());
}

unsigned char *bytes(QByteArray &data) {
    return reinterpret_cast<unsigned char *>(data.data());
}

} // namespace

QByteArray HistoryCipher::encrypt(const QByteArray &plain, const QByteArray &label) const {
    QByteArray nonce(NonceLength, Qt::Uninitialized);
    QByteArray encrypted(plain.size(), Qt::Uninitialized);
    QByteArray tag(TagLength, Qt::Uninitialized);
    int length = 0;
    int rest = 0;
    const Context context(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    const bool done = m_key.size() == KeyLength && context && RAND_bytes(bytes(nonce), NonceLength) == 1
        && EVP_EncryptInit_ex(context.get(), EVP_aes_256_gcm(), nullptr, bytes(m_key), bytes(nonce))
        && (label.isEmpty() || EVP_EncryptUpdate(context.get(), nullptr, &length, bytes(label), int(label.size())))
        && EVP_EncryptUpdate(context.get(), bytes(encrypted), &length, bytes(plain), int(plain.size()))
        && EVP_EncryptFinal_ex(context.get(), bytes(encrypted) + length, &rest)
        && EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_GET_TAG, TagLength, tag.data());
    return done ? nonce + encrypted + tag : QByteArray();
}

std::optional<QByteArray> HistoryCipher::decrypt(const QByteArray &sealed, const QByteArray &label) const {
    if (m_key.size() != KeyLength || sealed.size() < NonceLength + TagLength)
        return std::nullopt;
    const QByteArray nonce = sealed.first(NonceLength);
    const QByteArray encrypted = sealed.sliced(NonceLength, sealed.size() - NonceLength - TagLength);
    QByteArray tag = sealed.last(TagLength);
    QByteArray plain(encrypted.size(), Qt::Uninitialized);
    int length = 0;
    int rest = 0;
    const Context context(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    const bool done = context
        && EVP_DecryptInit_ex(context.get(), EVP_aes_256_gcm(), nullptr, bytes(m_key), bytes(nonce))
        && (label.isEmpty() || EVP_DecryptUpdate(context.get(), nullptr, &length, bytes(label), int(label.size())))
        && EVP_DecryptUpdate(context.get(), bytes(plain), &length, bytes(encrypted), int(encrypted.size()))
        && EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_SET_TAG, TagLength, tag.data())
        && EVP_DecryptFinal_ex(context.get(), bytes(plain) + length, &rest) > 0;
    return done ? std::optional(plain) : std::nullopt;
}

QByteArray HistoryCipher::hash(const QByteArray &plain) const {
    return QMessageAuthenticationCode::hash(plain, m_key, QCryptographicHash::Sha256);
}
