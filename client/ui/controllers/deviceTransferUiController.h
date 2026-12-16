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
    Q_PROPERTY(QStringList offeredServerIds READ offeredServerIds NOTIFY offeredServerIdsChanged)

public:
    explicit DeviceTransferUiController(DeviceTransferController *deviceTransferController, QObject *parent = nullptr);

    QString receiveQrCode() const;
    QString scannedDeviceName() const;
    QStringList offeredServerIds() const;

#if defined Q_OS_ANDROID
    static bool decodeQrCode(const QString &code);
#endif

public slots:
    void startReceiving();
    void stopReceiving();
    void openNetworkAccessSettings();

    void startScanning(const QStringList &serverIds, const QString &title, const QString &hint);
    bool processScannedCode(const QString &code);
    void send(const QStringList &serverIds);
    void cancelSending();

signals:
    void receiveQrCodeChanged();
    void scannedDeviceNameChanged();
    void offeredServerIdsChanged();
    void codeScanned();
    void invalidCodeScanned();
    void cameraAccessDenied();
    void packageReceived();
    void configsImported(const QStringList &serverIds);
    void alreadyOnDevice();
    void errorOccurred(amnezia::ErrorCode errorCode);
    void sent();
    void deviceUnreachable();
    void localNetworkDenied();
    void deviceRejected();
    void codeExpired();
    void sendFailed(amnezia::ErrorCode errorCode);

private:
    void handleSendFinished(amnezia::ErrorCode errorCode);
    void reportUnreachable();

    DeviceTransferController *m_deviceTransferController;

    QString m_receiveQrCode;
    std::optional<deviceTransfer::TransferCode> m_scannedCode;
    QStringList m_offeredServerIds;

#if defined Q_OS_ANDROID
    static DeviceTransferUiController *mInstance;
#endif
};

#endif // DEVICETRANSFERUICONTROLLER_H
