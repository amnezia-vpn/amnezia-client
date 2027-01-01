#include "cryptoUtils.h"

#include <memory>

#include <QDebug>

#include <openssl/err.h>
#include <openssl/kdf.h>
#include <openssl/pem.h>
#include <openssl/rand.h>

namespace
{
    constexpr int kAesKeySize = 32;   // AES-256
    constexpr int kAesIvSize = 16;    // CBC block size
    constexpr int kAesBlockSize = 16;
    constexpr int kX25519KeySize = 32;
    constexpr int kGcmTagSize = 16;

    QByteArray lastOpenSslError()
    {
        return QByteArray(ERR_error_string(ERR_get_error(), nullptr));
    }
}

QByteArray CryptoUtils::generateRandomBytes(int size)
{
    if (size <= 0) {
        qCritical() << "CryptoUtils::generateRandomBytes invalid size" << size;
        return {};
    }

    QByteArray buffer(size, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char *>(buffer.data()), size) != 1) {
        qCritical() << "CryptoUtils::generateRandomBytes RAND_bytes failed:" << lastOpenSslError();
        return {};
    }

    return buffer;
}

QByteArray CryptoUtils::encryptAes256Cbc(const QByteArray &data, const QByteArray &key, const QByteArray &iv)
{
    if (key.size() != kAesKeySize || iv.size() < kAesIvSize) {
        qCritical() << "CryptoUtils::encryptAes256Cbc invalid key/iv size" << key.size() << iv.size();
        return {};
    }

    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx { EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free };
    if (!ctx) {
        qCritical() << "CryptoUtils::encryptAes256Cbc EVP_CIPHER_CTX_new failed:" << lastOpenSslError();
        return {};
    }

    if (EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_cbc(), nullptr, reinterpret_cast<const unsigned char *>(key.constData()),
                           reinterpret_cast<const unsigned char *>(iv.constData()))
        != 1) {
        qCritical() << "CryptoUtils::encryptAes256Cbc EVP_EncryptInit_ex failed:" << lastOpenSslError();
        return {};
    }

    QByteArray cipherText(data.size() + kAesBlockSize, Qt::Uninitialized);
    int length = 0;
    int cipherTextLength = 0;

    if (EVP_EncryptUpdate(ctx.get(), reinterpret_cast<unsigned char *>(cipherText.data()), &length,
                          reinterpret_cast<const unsigned char *>(data.constData()), data.size())
        != 1) {
        qCritical() << "CryptoUtils::encryptAes256Cbc EVP_EncryptUpdate failed:" << lastOpenSslError();
        return {};
    }
    cipherTextLength = length;

    if (EVP_EncryptFinal_ex(ctx.get(), reinterpret_cast<unsigned char *>(cipherText.data()) + cipherTextLength, &length) != 1) {
        qCritical() << "CryptoUtils::encryptAes256Cbc EVP_EncryptFinal_ex failed:" << lastOpenSslError();
        return {};
    }
    cipherTextLength += length;

    cipherText.resize(cipherTextLength);
    return cipherText;
}

QByteArray CryptoUtils::decryptAes256Cbc(const QByteArray &data, const QByteArray &key, const QByteArray &iv)
{
    if (key.size() != kAesKeySize || iv.size() < kAesIvSize) {
        qCritical() << "CryptoUtils::decryptAes256Cbc invalid key/iv size" << key.size() << iv.size();
        return {};
    }

    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx { EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free };
    if (!ctx) {
        qCritical() << "CryptoUtils::decryptAes256Cbc EVP_CIPHER_CTX_new failed:" << lastOpenSslError();
        return {};
    }

    if (EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_cbc(), nullptr, reinterpret_cast<const unsigned char *>(key.constData()),
                           reinterpret_cast<const unsigned char *>(iv.constData()))
        != 1) {
        qCritical() << "CryptoUtils::decryptAes256Cbc EVP_DecryptInit_ex failed:" << lastOpenSslError();
        return {};
    }

    QByteArray plainText(data.size() + kAesBlockSize, Qt::Uninitialized);
    int length = 0;
    int plainTextLength = 0;

    if (EVP_DecryptUpdate(ctx.get(), reinterpret_cast<unsigned char *>(plainText.data()), &length,
                          reinterpret_cast<const unsigned char *>(data.constData()), data.size())
        != 1) {
        qCritical() << "CryptoUtils::decryptAes256Cbc EVP_DecryptUpdate failed:" << lastOpenSslError();
        return {};
    }
    plainTextLength = length;

    if (EVP_DecryptFinal_ex(ctx.get(), reinterpret_cast<unsigned char *>(plainText.data()) + plainTextLength, &length) != 1) {
        qCritical() << "CryptoUtils::decryptAes256Cbc EVP_DecryptFinal_ex failed:" << lastOpenSslError();
        return {};
    }
    plainTextLength += length;

    plainText.resize(plainTextLength);
    return plainText;
}

EVP_PKEY *CryptoUtils::loadPublicKeyFromPem(const QByteArray &pem)
{
    std::unique_ptr<BIO, decltype(&BIO_free)> bio { BIO_new_mem_buf(pem.constData(), pem.size()), BIO_free };
    if (!bio) {
        qCritical() << "CryptoUtils::loadPublicKeyFromPem BIO_new_mem_buf failed:" << lastOpenSslError();
        return nullptr;
    }

    EVP_PKEY *key = PEM_read_bio_PUBKEY(bio.get(), nullptr, nullptr, nullptr);
    if (!key) {
        qCritical() << "CryptoUtils::loadPublicKeyFromPem PEM_read_bio_PUBKEY failed:" << lastOpenSslError();
        return nullptr;
    }

    return key;
}

QByteArray CryptoUtils::rsaEncrypt(const QByteArray &data, EVP_PKEY *publicKey, int padding)
{
    if (!publicKey) {
        qCritical() << "CryptoUtils::rsaEncrypt public key is null";
        return {};
    }

    std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> ctx { EVP_PKEY_CTX_new(publicKey, nullptr), EVP_PKEY_CTX_free };
    if (!ctx) {
        qCritical() << "CryptoUtils::rsaEncrypt EVP_PKEY_CTX_new failed:" << lastOpenSslError();
        return {};
    }

    if (EVP_PKEY_encrypt_init(ctx.get()) != 1) {
        qCritical() << "CryptoUtils::rsaEncrypt EVP_PKEY_encrypt_init failed:" << lastOpenSslError();
        return {};
    }

    if (EVP_PKEY_CTX_set_rsa_padding(ctx.get(), padding) != 1) {
        qCritical() << "CryptoUtils::rsaEncrypt EVP_PKEY_CTX_set_rsa_padding failed:" << lastOpenSslError();
        return {};
    }

    const auto *plainData = reinterpret_cast<const unsigned char *>(data.constData());

    std::size_t cipherTextLength = 0;
    if (EVP_PKEY_encrypt(ctx.get(), nullptr, &cipherTextLength, plainData, data.size()) != 1) {
        qCritical() << "CryptoUtils::rsaEncrypt couldn't determine buffer length:" << lastOpenSslError();
        return {};
    }

    QByteArray cipherText(static_cast<int>(cipherTextLength), Qt::Uninitialized);
    if (EVP_PKEY_encrypt(ctx.get(), reinterpret_cast<unsigned char *>(cipherText.data()), &cipherTextLength, plainData, data.size())
        != 1) {
        qCritical() << "CryptoUtils::rsaEncrypt EVP_PKEY_encrypt failed:" << lastOpenSslError();
        return {};
    }

    cipherText.resize(static_cast<int>(cipherTextLength));
    return cipherText;
}

bool CryptoUtils::generateX25519KeyPair(QByteArray &privateKey, QByteArray &publicKey)
{
    std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> ctx { EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, nullptr),
                                                                      EVP_PKEY_CTX_free };
    EVP_PKEY *rawKey = nullptr;
    if (!ctx || EVP_PKEY_keygen_init(ctx.get()) != 1 || EVP_PKEY_keygen(ctx.get(), &rawKey) != 1) {
        qCritical() << "CryptoUtils::generateX25519KeyPair keygen failed:" << lastOpenSslError();
        return false;
    }
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key { rawKey, EVP_PKEY_free };

    privateKey = QByteArray(kX25519KeySize, Qt::Uninitialized);
    publicKey = QByteArray(kX25519KeySize, Qt::Uninitialized);
    std::size_t privateKeyLength = kX25519KeySize;
    std::size_t publicKeyLength = kX25519KeySize;
    if (EVP_PKEY_get_raw_private_key(key.get(), reinterpret_cast<unsigned char *>(privateKey.data()), &privateKeyLength)
                != 1
        || EVP_PKEY_get_raw_public_key(key.get(), reinterpret_cast<unsigned char *>(publicKey.data()), &publicKeyLength)
                != 1) {
        qCritical() << "CryptoUtils::generateX25519KeyPair raw key export failed:" << lastOpenSslError();
        privateKey.clear();
        publicKey.clear();
        return false;
    }

    return true;
}

QByteArray CryptoUtils::x25519SharedSecret(const QByteArray &privateKey, const QByteArray &peerPublicKey)
{
    if (privateKey.size() != kX25519KeySize || peerPublicKey.size() != kX25519KeySize) {
        qCritical() << "CryptoUtils::x25519SharedSecret invalid key size" << privateKey.size() << peerPublicKey.size();
        return {};
    }

    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> ownKey {
        EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr,
                                     reinterpret_cast<const unsigned char *>(privateKey.constData()), privateKey.size()),
        EVP_PKEY_free
    };
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> peerKey {
        EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, nullptr,
                                    reinterpret_cast<const unsigned char *>(peerPublicKey.constData()),
                                    peerPublicKey.size()),
        EVP_PKEY_free
    };
    if (!ownKey || !peerKey) {
        qCritical() << "CryptoUtils::x25519SharedSecret key load failed:" << lastOpenSslError();
        return {};
    }

    std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> ctx { EVP_PKEY_CTX_new(ownKey.get(), nullptr),
                                                                      EVP_PKEY_CTX_free };
    if (!ctx || EVP_PKEY_derive_init(ctx.get()) != 1 || EVP_PKEY_derive_set_peer(ctx.get(), peerKey.get()) != 1) {
        qCritical() << "CryptoUtils::x25519SharedSecret derive init failed:" << lastOpenSslError();
        return {};
    }

    std::size_t secretLength = 0;
    if (EVP_PKEY_derive(ctx.get(), nullptr, &secretLength) != 1) {
        qCritical() << "CryptoUtils::x25519SharedSecret couldn't determine secret length:" << lastOpenSslError();
        return {};
    }

    QByteArray secret(static_cast<int>(secretLength), Qt::Uninitialized);
    if (EVP_PKEY_derive(ctx.get(), reinterpret_cast<unsigned char *>(secret.data()), &secretLength) != 1) {
        qCritical() << "CryptoUtils::x25519SharedSecret derive failed:" << lastOpenSslError();
        return {};
    }

    secret.resize(static_cast<int>(secretLength));
    return secret;
}

QByteArray CryptoUtils::hkdfSha256(const QByteArray &secret, const QByteArray &salt, const QByteArray &info, int length)
{
    if (secret.isEmpty() || length <= 0) {
        qCritical() << "CryptoUtils::hkdfSha256 invalid input" << secret.size() << length;
        return {};
    }

    std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> ctx { EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, nullptr),
                                                                      EVP_PKEY_CTX_free };
    if (!ctx || EVP_PKEY_derive_init(ctx.get()) != 1 || EVP_PKEY_CTX_set_hkdf_md(ctx.get(), EVP_sha256()) != 1
        || EVP_PKEY_CTX_set1_hkdf_salt(ctx.get(), reinterpret_cast<const unsigned char *>(salt.constData()), salt.size())
                != 1
        || EVP_PKEY_CTX_set1_hkdf_key(ctx.get(), reinterpret_cast<const unsigned char *>(secret.constData()),
                                      secret.size())
                != 1
        || EVP_PKEY_CTX_add1_hkdf_info(ctx.get(), reinterpret_cast<const unsigned char *>(info.constData()), info.size())
                != 1) {
        qCritical() << "CryptoUtils::hkdfSha256 setup failed:" << lastOpenSslError();
        return {};
    }

    QByteArray output(length, Qt::Uninitialized);
    std::size_t outputLength = static_cast<std::size_t>(length);
    if (EVP_PKEY_derive(ctx.get(), reinterpret_cast<unsigned char *>(output.data()), &outputLength) != 1) {
        qCritical() << "CryptoUtils::hkdfSha256 derive failed:" << lastOpenSslError();
        return {};
    }

    return output;
}

QByteArray CryptoUtils::encryptAes256Gcm(const QByteArray &data, const QByteArray &key, const QByteArray &nonce,
                                         const QByteArray &aad)
{
    if (key.size() != kAesKeySize || nonce.isEmpty()) {
        qCritical() << "CryptoUtils::encryptAes256Gcm invalid key/nonce size" << key.size() << nonce.size();
        return {};
    }

    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx { EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free };
    if (!ctx || EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, nonce.size(), nullptr) != 1
        || EVP_EncryptInit_ex(ctx.get(), nullptr, nullptr, reinterpret_cast<const unsigned char *>(key.constData()),
                              reinterpret_cast<const unsigned char *>(nonce.constData()))
                != 1) {
        qCritical() << "CryptoUtils::encryptAes256Gcm init failed:" << lastOpenSslError();
        return {};
    }

    int length = 0;
    if (!aad.isEmpty()
        && EVP_EncryptUpdate(ctx.get(), nullptr, &length, reinterpret_cast<const unsigned char *>(aad.constData()),
                             aad.size())
                != 1) {
        qCritical() << "CryptoUtils::encryptAes256Gcm aad failed:" << lastOpenSslError();
        return {};
    }

    QByteArray cipherText(data.size() + kGcmTagSize, Qt::Uninitialized);
    if (EVP_EncryptUpdate(ctx.get(), reinterpret_cast<unsigned char *>(cipherText.data()), &length,
                          reinterpret_cast<const unsigned char *>(data.constData()), data.size())
        != 1) {
        qCritical() << "CryptoUtils::encryptAes256Gcm EVP_EncryptUpdate failed:" << lastOpenSslError();
        return {};
    }
    int cipherTextLength = length;

    if (EVP_EncryptFinal_ex(ctx.get(), reinterpret_cast<unsigned char *>(cipherText.data()) + cipherTextLength, &length)
        != 1) {
        qCritical() << "CryptoUtils::encryptAes256Gcm EVP_EncryptFinal_ex failed:" << lastOpenSslError();
        return {};
    }
    cipherTextLength += length;

    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, kGcmTagSize, cipherText.data() + cipherTextLength) != 1) {
        qCritical() << "CryptoUtils::encryptAes256Gcm get tag failed:" << lastOpenSslError();
        return {};
    }

    cipherText.resize(cipherTextLength + kGcmTagSize);
    return cipherText;
}

QByteArray CryptoUtils::decryptAes256Gcm(const QByteArray &data, const QByteArray &key, const QByteArray &nonce,
                                         const QByteArray &aad)
{
    if (key.size() != kAesKeySize || nonce.isEmpty() || data.size() < kGcmTagSize) {
        qWarning() << "CryptoUtils::decryptAes256Gcm invalid key/nonce/data size" << key.size() << nonce.size()
                   << data.size();
        return {};
    }

    const QByteArray cipherText = data.left(data.size() - kGcmTagSize);
    QByteArray tag = data.right(kGcmTagSize);

    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx { EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free };
    if (!ctx || EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, nonce.size(), nullptr) != 1
        || EVP_DecryptInit_ex(ctx.get(), nullptr, nullptr, reinterpret_cast<const unsigned char *>(key.constData()),
                              reinterpret_cast<const unsigned char *>(nonce.constData()))
                != 1) {
        qCritical() << "CryptoUtils::decryptAes256Gcm init failed:" << lastOpenSslError();
        return {};
    }

    int length = 0;
    if (!aad.isEmpty()
        && EVP_DecryptUpdate(ctx.get(), nullptr, &length, reinterpret_cast<const unsigned char *>(aad.constData()),
                             aad.size())
                != 1) {
        qCritical() << "CryptoUtils::decryptAes256Gcm aad failed:" << lastOpenSslError();
        return {};
    }

    QByteArray plainText(cipherText.size() + kAesBlockSize, Qt::Uninitialized);
    if (EVP_DecryptUpdate(ctx.get(), reinterpret_cast<unsigned char *>(plainText.data()), &length,
                          reinterpret_cast<const unsigned char *>(cipherText.constData()), cipherText.size())
        != 1) {
        qCritical() << "CryptoUtils::decryptAes256Gcm EVP_DecryptUpdate failed:" << lastOpenSslError();
        return {};
    }
    int plainTextLength = length;

    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, kGcmTagSize, tag.data()) != 1) {
        qCritical() << "CryptoUtils::decryptAes256Gcm set tag failed:" << lastOpenSslError();
        return {};
    }

    if (EVP_DecryptFinal_ex(ctx.get(), reinterpret_cast<unsigned char *>(plainText.data()) + plainTextLength, &length)
        != 1) {
        qWarning() << "CryptoUtils::decryptAes256Gcm authentication failed";
        return {};
    }
    plainTextLength += length;

    plainText.resize(plainTextLength);
    return plainText;
}
