#ifndef DEVICETRANSFERSENDER_H
#define DEVICETRANSFERSENDER_H

#include <QElapsedTimer>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>

#include "core/utils/deviceTransfer/deviceTransferCode.h"
#include "core/utils/errorCodes.h"

class QNetworkReply;

class DeviceTransferSender : public QObject
{
    Q_OBJECT

public:
    explicit DeviceTransferSender(QObject *parent = nullptr);

    void send(const deviceTransfer::TransferCode &code, const QByteArray &sealedPackage);
    void cancel();

signals:
    void finished(amnezia::ErrorCode errorCode);

private:
    void handleReplyFinished(QNetworkReply *reply);

    QNetworkAccessManager m_networkManager;
    QList<QNetworkReply *> m_replies;
    QElapsedTimer m_elapsedTimer;
    bool m_isRefused = false;
    bool m_isRejected = false;
};

#endif // DEVICETRANSFERSENDER_H
