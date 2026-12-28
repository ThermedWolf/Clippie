#pragma once

#include <QSslCertificate>
#include <QSslKey>
#include <QString>

// The key pair that proves which device this is. The certificate is not signed
// by anyone: devices recognize each other by its fingerprint.
class DeviceIdentity {
public:
    // Reads the identity in `path`, or makes a new one there.
    static DeviceIdentity loadOrCreate(const QString &path);
    // The fingerprint, as 64 hexadecimal digits.
    static QString idOf(const QSslCertificate &certificate);
    static bool isId(const QString &text);

    bool isValid() const { return !m_key.isNull() && !m_certificate.isNull(); }
    QString id() const { return idOf(m_certificate); }
    const QSslKey &key() const { return m_key; }
    const QSslCertificate &certificate() const { return m_certificate; }

private:
    static DeviceIdentity fromPem(const QByteArray &pem);

    QSslKey m_key;
    QSslCertificate m_certificate;
};
