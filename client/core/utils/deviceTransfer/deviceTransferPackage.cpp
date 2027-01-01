#include "deviceTransferPackage.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "core/utils/deviceTransfer/deviceTransferCode.h"
#include "cryptoUtils.h"

namespace
{
    constexpr int nonceSize = 12;
    constexpr int aesKeySize = 32;
    constexpr int tagSize = 16;
    constexpr QLatin1String hkdfInfo("amnezia transfer v1");
    constexpr QLatin1String versionKey("v");
    constexpr QLatin1String configsKey("configs");

    QByteArray deriveKey(const QByteArray &ownPrivateKey, const QByteArray &peerPublicKey,
                         const QByteArray &senderPublicKey, const QByteArray &receiverPublicKey)
    {
        const QByteArray sharedSecret = CryptoUtils::x25519SharedSecret(ownPrivateKey, peerPublicKey);
        if (sharedSecret.isEmpty()) {
            return {};
        }
        return CryptoUtils::hkdfSha256(sharedSecret, senderPublicKey + receiverPublicKey, hkdfInfo.latin1(), aesKeySize);
    }
}

std::optional<deviceTransfer::KeyPair> deviceTransfer::KeyPair::generate()
{
    KeyPair keys;
    if (!CryptoUtils::generateX25519KeyPair(keys.privateKey, keys.publicKey)) {
        return std::nullopt;
    }
    return keys;
}

QByteArray deviceTransfer::sealPackage(const QByteArray &receiverPublicKey, const QStringList &configs)
{
    const auto senderKeys = KeyPair::generate();
    if (!senderKeys) {
        return {};
    }

    const QByteArray key = deriveKey(senderKeys->privateKey, receiverPublicKey, senderKeys->publicKey, receiverPublicKey);
    const QByteArray nonce = CryptoUtils::generateRandomBytes(nonceSize);
    if (key.isEmpty() || nonce.isEmpty()) {
        return {};
    }

    QJsonObject package;
    package[versionKey] = protocolVersion;
    package[configsKey] = QJsonArray::fromStringList(configs);
    const QByteArray plainText = qCompress(QJsonDocument(package).toJson(QJsonDocument::Compact));

    const QByteArray cipherText = CryptoUtils::encryptAes256Gcm(plainText, key, nonce, receiverPublicKey);
    if (cipherText.isEmpty()) {
        return {};
    }

    QByteArray sealed;
    sealed.append(static_cast<char>(protocolVersion));
    sealed.append(senderKeys->publicKey);
    sealed.append(nonce);
    sealed.append(cipherText);
    return sealed;
}

std::optional<QStringList> deviceTransfer::openPackage(const KeyPair &receiverKeys, const QByteArray &sealed)
{
    if (sealed.size() < 1 + publicKeySize + nonceSize + tagSize || sealed.at(0) != static_cast<char>(protocolVersion)) {
        return std::nullopt;
    }

    const QByteArray senderPublicKey = sealed.mid(1, publicKeySize);
    const QByteArray nonce = sealed.mid(1 + publicKeySize, nonceSize);
    const QByteArray cipherText = sealed.mid(1 + publicKeySize + nonceSize);

    const QByteArray key = deriveKey(receiverKeys.privateKey, senderPublicKey, senderPublicKey, receiverKeys.publicKey);
    if (key.isEmpty()) {
        return std::nullopt;
    }

    const QByteArray plainText = CryptoUtils::decryptAes256Gcm(cipherText, key, nonce, receiverKeys.publicKey);
    if (plainText.isEmpty()) {
        return std::nullopt;
    }

    const QJsonObject package = QJsonDocument::fromJson(qUncompress(plainText)).object();
    if (package.value(versionKey).toInt() != protocolVersion) {
        return std::nullopt;
    }

    QStringList configs;
    for (const QJsonValue &value : package.value(configsKey).toArray()) {
        const QString config = value.toString();
        if (!config.isEmpty()) {
            configs.append(config);
        }
    }
    if (configs.isEmpty()) {
        return std::nullopt;
    }
    return configs;
}
