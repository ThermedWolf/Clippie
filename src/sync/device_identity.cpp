#include "device_identity.h"

#include <QCryptographicHash>
#include <QFile>
#include <QRegularExpression>
#include <memory>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

#include "private_file.h"

namespace {

template <auto Free> struct Deleter {
    template <typename T> void operator()(T *object) const { Free(object); }
};
using KeyPointer = std::unique_ptr<EVP_PKEY, Deleter<EVP_PKEY_free>>;
using CertificatePointer = std::unique_ptr<X509, Deleter<X509_free>>;
using NamePointer = std::unique_ptr<X509_NAME, Deleter<X509_NAME_free>>;
using BufferPointer = std::unique_ptr<BIO, Deleter<BIO_free_all>>;

constexpr int ValidDays = 100 * 365;
constexpr long ClockSlackSeconds = 24 * 60 * 60;

// Qt can use certificates but not make them. Empty when OpenSSL fails.
QByteArray createPem() {
    const KeyPointer key(EVP_EC_gen("P-256"));
    const CertificatePointer certificate(X509_new());
    const NamePointer name(X509_NAME_new());
    const BufferPointer pem(BIO_new(BIO_s_mem()));
    if (!key || !certificate || !name || !pem)
        return {};
    const auto *commonName = reinterpret_cast<const unsigned char *>("Clippie");
    const bool made = X509_set_version(certificate.get(), 2)
        && ASN1_INTEGER_set(X509_get_serialNumber(certificate.get()), 1)
        && X509_gmtime_adj(X509_getm_notBefore(certificate.get()), -ClockSlackSeconds)
        && X509_time_adj_ex(X509_getm_notAfter(certificate.get()), ValidDays, 0, nullptr)
        && X509_NAME_add_entry_by_txt(name.get(), "CN", MBSTRING_ASC, commonName, -1, -1, 0)
        && X509_set_subject_name(certificate.get(), name.get()) && X509_set_issuer_name(certificate.get(), name.get())
        && X509_set_pubkey(certificate.get(), key.get()) && X509_sign(certificate.get(), key.get(), EVP_sha256())
        && PEM_write_bio_PrivateKey(pem.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr)
        && PEM_write_bio_X509(pem.get(), certificate.get());
    if (!made)
        return {};
    char *data = nullptr;
    const long size = BIO_get_mem_data(pem.get(), &data);
    return QByteArray(data, qsizetype(size));
}

} // namespace

DeviceIdentity DeviceIdentity::loadOrCreate(const QString &path) {
    if (!createPrivateFile(path))
        return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite))
        return {};
    const DeviceIdentity saved = fromPem(file.readAll());
    if (saved.isValid())
        return saved;
    const QByteArray pem = createPem();
    const bool written = file.resize(0) && file.seek(0) && file.write(pem) == pem.size() && file.flush();
    return written ? fromPem(pem) : DeviceIdentity();
}

QString DeviceIdentity::idOf(const QSslCertificate &certificate) {
    return QString::fromLatin1(certificate.digest(QCryptographicHash::Sha256).toHex());
}

bool DeviceIdentity::isId(const QString &text) {
    static const QRegularExpression id(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    return id.match(text).hasMatch();
}

DeviceIdentity DeviceIdentity::fromPem(const QByteArray &pem) {
    DeviceIdentity identity;
    identity.m_key = QSslKey(pem, QSsl::Ec);
    identity.m_certificate = QSslCertificate(pem);
    return identity;
}
