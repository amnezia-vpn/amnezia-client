#ifndef DEVICETRANSFERUICONTROLLER_H
#define DEVICETRANSFERUICONTROLLER_H

#include <optional>

#include <QObject>

#include "core/controllers/deviceTransferController.h"

class DeviceTransferUiController : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString receiveQrCode READ receiveQrCode NOTIFY receiveQrCodeChanged)
    Q_PROPERTY(QString scannedDeviceName READ scannedDeviceName NOTIFY scannedDeviceNameChanged)
    Q_PROPERTY(bool isIncomingBlocked READ isIncomingBlocked NOTIFY isIncomingBlockedChanged)
    Q_PROPERTY(bool isCheckingIncoming READ isCheckingIncoming NOTIFY isCheckingIncomingChanged)

public:
    explicit DeviceTransferUiController(DeviceTransferController *deviceTransferController, QObject *parent = nullptr);

    QString receiveQrCode() const;
    QString scannedDeviceName() const;
    bool isIncomingBlocked() const;
    bool isCheckingIncoming() const;

#if defined Q_OS_ANDROID
    static bool decodeQrCode(const QString &code);
#endif

public slots:
    void startReceiving();
    void stopReceiving();
    void checkIncomingConnections();
    void openNetworkAccessSettings();

    void startScanning(const QString &title, const QString &hint);
    bool processScannedCode(const QString &code);
    void send(const QString &serverId);
    void cancelSending();

signals:
    void receiveQrCodeChanged();
    void scannedDeviceNameChanged();
    void isIncomingBlockedChanged();
    void isCheckingIncomingChanged();
    void codeScanned();
    void cameraAccessDenied();
    void packageReceived();
    void errorOccurred(amnezia::ErrorCode errorCode);
    void sent();
    void deviceUnreachable();
    void localNetworkDenied();
    void deviceRejected();
    void sendFailed(amnezia::ErrorCode errorCode);

private:
    void handleSendFinished(amnezia::ErrorCode errorCode);
    void reportUnreachable();
    void setIncomingBlocked(bool isBlocked);
    void setCheckingIncoming(bool isChecking);

    DeviceTransferController *m_deviceTransferController;

    QString m_receiveQrCode;
    bool m_isIncomingBlocked = false;
    bool m_isCheckingIncoming = false;
    std::optional<deviceTransfer::TransferCode> m_scannedCode;

#if defined Q_OS_ANDROID
    static DeviceTransferUiController *mInstance;
#endif
};

#endif // DEVICETRANSFERUICONTROLLER_H
