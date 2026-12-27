#pragma once

#include "identitymanager.h"
#include "nvhttp.h"

#include <openssl/x509.h>
#include <openssl/evp.h>

class NvPairingManager
{
public:
    enum PairState
    {
        PAIRED,
        PIN_WRONG,
        FAILED,
        ALREADY_IN_PROGRESS,
        // Only with a one-time password: the PC has none now, or doesn't answer the request for one
        OTP_NOT_ACTIVE,
        OTP_NOT_AVAILABLE
    };

    explicit NvPairingManager(NvComputer* computer);

    ~NvPairingManager();

    // With a passphrase, which can be empty, the PIN is that of a one-time password from Apollo.
    // Either way the PC must prove that it knows the PIN before its certificate is trusted.
    PairState
    pair(QString appVersion, QString pin, QSslCertificate& serverCert, const QString* otpPassphrase = nullptr);

private:
    QByteArray
    generateRandomBytes(int length);

    QByteArray
    saltPin(const QByteArray& salt, QString pin);

    QByteArray
    encrypt(const QByteArray& plaintext, const QByteArray& key);

    QByteArray
    decrypt(const QByteArray& ciphertext, const QByteArray& key);

    QByteArray
    getSignatureFromPemCert(const QByteArray& certificate);

    bool
    verifySignature(const QByteArray& data, const QByteArray& signature, const QByteArray& serverCertificate);

    // Whether the certificate is signed with its own key
    bool
    isSelfSigned(const QByteArray& certificate);

    QByteArray
    signMessage(const QByteArray& message);

    // Has the PC forget this attempt, or the next one fails. Never throws.
    void
    giveUp();

    NvHTTP m_Http;
    X509* m_Cert;
    EVP_PKEY* m_PrivateKey;
};
