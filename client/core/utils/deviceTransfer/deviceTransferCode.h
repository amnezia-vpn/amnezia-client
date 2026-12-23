#ifndef DEVICETRANSFERCODE_H
#define DEVICETRANSFERCODE_H

#include <optional>

#include <QByteArray>
#include <QHostAddress>
#include <QString>
#include <QStringList>

namespace deviceTransfer
{
    constexpr int protocolVersion = 1;
    constexpr int publicKeySize = 32;

    struct TransferCode
    {
        QString deviceName;
        QStringList addresses;
        quint16 port = 0;
        QByteArray publicKey;

        QString toLink() const;
        static std::optional<TransferCode> parse(const QString &text);
    };

    bool isLanAddress(const QHostAddress &address);
    QStringList localLanAddresses();
    QString localDeviceName();
}

#endif // DEVICETRANSFERCODE_H
