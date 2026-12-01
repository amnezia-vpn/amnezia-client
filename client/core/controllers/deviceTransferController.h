#ifndef DEVICETRANSFERCONTROLLER_H
#define DEVICETRANSFERCONTROLLER_H

#include <QObject>
#include <QStringList>

#include "core/utils/deviceTransfer/deviceTransferCode.h"
#include "core/utils/deviceTransfer/deviceTransferReceiver.h"
#include "core/utils/deviceTransfer/deviceTransferSender.h"
#include "core/utils/errorCodes.h"

class SecureServersRepository;
class ExportController;
class ImportController;
class SubscriptionController;

class DeviceTransferController : public QObject
{
    Q_OBJECT

public:
    DeviceTransferController(SecureServersRepository *serversRepository, ExportController *exportController,
                             ImportController *importController, SubscriptionController *subscriptionController,
                             QObject *parent = nullptr);

    amnezia::ErrorCode startReceiving();
    void stopReceiving();
    QString receiveLink() const;
    bool checkIncomingConnections();

    void send(const deviceTransfer::TransferCode &code, const QStringList &serverIds);
    void cancelSending();

signals:
    void packageReceived();
    void incomingConnectionsChecked(bool isAllowed);
    void importFailed(amnezia::ErrorCode errorCode);
    void sendFinished(amnezia::ErrorCode errorCode);

private:
    amnezia::ErrorCode exportServerConfig(const QString &serverId, QString &config);
    void importConfigs(const QStringList &configs);

    SecureServersRepository *m_serversRepository;
    ExportController *m_exportController;
    ImportController *m_importController;
    SubscriptionController *m_subscriptionController;

    DeviceTransferReceiver m_receiver;
    DeviceTransferSender m_sender;
};

#endif // DEVICETRANSFERCONTROLLER_H
