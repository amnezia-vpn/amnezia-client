#ifndef DEVICETRANSFERRECEIVER_H
#define DEVICETRANSFERRECEIVER_H

#include <optional>

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTcpServer>

#include "core/utils/deviceTransfer/deviceTransferCode.h"
#include "core/utils/deviceTransfer/deviceTransferPackage.h"

class QTcpSocket;

class DeviceTransferReceiver : public QObject
{
    Q_OBJECT

public:
    explicit DeviceTransferReceiver(QObject *parent = nullptr);

    bool start(const QStringList &addresses, const QString &deviceName);
    void stop();

    deviceTransfer::TransferCode code() const;

    bool checkIncomingConnections();

signals:
    void packageReceived(const QStringList &configs);
    void incomingConnectionsChecked(bool isAllowed);

private:
    void finishIncomingCheck(bool isAllowed);
    void dropProbe();
    void handleNewConnection();
    void handleReadyRead(QTcpSocket *socket);
    void respond(QTcpSocket *socket, int statusCode);

    QTcpServer m_server;
    std::optional<deviceTransfer::KeyPair> m_keys;
    deviceTransfer::TransferCode m_code;
    QHash<QTcpSocket *, QByteArray> m_buffers;
    bool m_isPackageAccepted = false;
    QTcpSocket *m_probe = nullptr;
};

#endif // DEVICETRANSFERRECEIVER_H
