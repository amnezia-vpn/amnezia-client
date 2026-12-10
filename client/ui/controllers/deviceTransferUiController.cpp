#include "deviceTransferUiController.h"

#include "core/utils/qrCodeUtils.h"

#ifdef Q_OS_ANDROID
    #include "platforms/android/android_controller.h"
#endif

#ifdef Q_OS_IOS
    #include "platforms/ios/iosLocalNetwork.h"
    #include "platforms/ios/iosQrScanner.h"
#endif

#if defined Q_OS_ANDROID
DeviceTransferUiController *DeviceTransferUiController::mInstance = nullptr;
#endif

DeviceTransferUiController::DeviceTransferUiController(DeviceTransferController *deviceTransferController, QObject *parent)
    : QObject(parent), m_deviceTransferController(deviceTransferController)
{
#if defined Q_OS_ANDROID
    mInstance = this;
#endif

    connect(m_deviceTransferController, &DeviceTransferController::packageReceived, this, [this]() {
        m_receiveQrCode.clear();
        emit receiveQrCodeChanged();
        emit packageReceived();
    });
    connect(m_deviceTransferController, &DeviceTransferController::configsImported, this,
            &DeviceTransferUiController::configsImported);
    connect(m_deviceTransferController, &DeviceTransferController::alreadyOnDevice, this,
            &DeviceTransferUiController::alreadyOnDevice);
    connect(m_deviceTransferController, &DeviceTransferController::importFailed, this,
            &DeviceTransferUiController::errorOccurred);
    connect(m_deviceTransferController, &DeviceTransferController::sendFinished, this,
            &DeviceTransferUiController::handleSendFinished);
}

QString DeviceTransferUiController::receiveQrCode() const
{
    return m_receiveQrCode;
}

QString DeviceTransferUiController::scannedDeviceName() const
{
    return m_scannedCode ? m_scannedCode->deviceName : QString();
}

QStringList DeviceTransferUiController::offeredServerIds() const
{
    return m_offeredServerIds;
}

void DeviceTransferUiController::startReceiving()
{
    const amnezia::ErrorCode errorCode = m_deviceTransferController->startReceiving();
    m_receiveQrCode = errorCode == amnezia::ErrorCode::NoError
            ? qrCodeUtils::generatePlainQrCodeImage(m_deviceTransferController->receiveLink().toUtf8())
            : QString();
    emit receiveQrCodeChanged();

    if (errorCode != amnezia::ErrorCode::NoError) {
        emit errorOccurred(errorCode);
    }
}

void DeviceTransferUiController::stopReceiving()
{
    m_deviceTransferController->stopReceiving();
    m_receiveQrCode.clear();
    emit receiveQrCodeChanged();
}

void DeviceTransferUiController::openNetworkAccessSettings()
{
#if defined Q_OS_IOS
    iosLocalNetwork::openSettings();
#endif
}

void DeviceTransferUiController::startScanning(const QStringList &serverIds, const QString &title, const QString &hint)
{
    m_offeredServerIds = serverIds;
    emit offeredServerIdsChanged();

#if defined Q_OS_ANDROID
    AndroidController::instance()->startDeviceTransferQrReaderActivity(title, hint);
#elif defined Q_OS_IOS
    iosQrScanner::present(
            title, hint, [this](const QString &code) { return processScannedCode(code); },
            [this]() { emit cameraAccessDenied(); });
#else
    Q_UNUSED(title);
    Q_UNUSED(hint);
#endif
}

bool DeviceTransferUiController::processScannedCode(const QString &code)
{
    const auto transferCode = deviceTransfer::TransferCode::parse(code);
    if (!transferCode) {
        emit invalidCodeScanned();
        return true;
    }

    m_scannedCode = transferCode;
    emit scannedDeviceNameChanged();
    emit codeScanned();
    return true;
}

void DeviceTransferUiController::send(const QStringList &serverIds)
{
    if (!m_scannedCode) {
        emit sendFailed(amnezia::ErrorCode::DeviceTransferInvalidCodeError);
        return;
    }
    m_deviceTransferController->send(*m_scannedCode, serverIds);
}

void DeviceTransferUiController::cancelSending()
{
    m_deviceTransferController->cancelSending();
}

void DeviceTransferUiController::reportUnreachable()
{
#if defined Q_OS_IOS
    if (m_scannedCode && !m_scannedCode->addresses.isEmpty()) {
        iosLocalNetwork::checkAccess(m_scannedCode->addresses.first(), m_scannedCode->port, [this](bool isDenied) {
            if (isDenied) {
                emit localNetworkDenied();
            } else {
                emit deviceUnreachable();
            }
        });
        return;
    }
#endif
    emit deviceUnreachable();
}

void DeviceTransferUiController::handleSendFinished(amnezia::ErrorCode errorCode)
{
    switch (errorCode) {
    case amnezia::ErrorCode::NoError: emit sent(); break;
    case amnezia::ErrorCode::DeviceTransferUnreachableError: reportUnreachable(); break;
    case amnezia::ErrorCode::DeviceTransferRejectedError: emit deviceRejected(); break;
    case amnezia::ErrorCode::DeviceTransferRefusedError: emit codeExpired(); break;
    default: emit sendFailed(errorCode); break;
    }
}

#if defined Q_OS_ANDROID
bool DeviceTransferUiController::decodeQrCode(const QString &code)
{
    if (!mInstance) {
        return false;
    }
    QMetaObject::invokeMethod(mInstance, [code]() { mInstance->processScannedCode(code); }, Qt::QueuedConnection);
    return true;
}
#endif
