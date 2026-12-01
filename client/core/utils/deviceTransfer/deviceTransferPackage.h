#ifndef DEVICETRANSFERPACKAGE_H
#define DEVICETRANSFERPACKAGE_H

#include <optional>

#include <QByteArray>
#include <QStringList>

namespace deviceTransfer
{
    struct KeyPair
    {
        QByteArray privateKey;
        QByteArray publicKey;

        static std::optional<KeyPair> generate();
    };

    QByteArray sealPackage(const QByteArray &receiverPublicKey, const QStringList &configs);
    std::optional<QStringList> openPackage(const KeyPair &receiverKeys, const QByteArray &sealed);
}

#endif // DEVICETRANSFERPACKAGE_H
