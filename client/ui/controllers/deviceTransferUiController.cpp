#include "deviceTransferUiController.h"

#include <QDesktopServices>
#include <QOperatingSystemVersion>
#include <QUrl>

#include "core/utils/qrCodeUtils.h"
#include "logger.h"

#ifdef Q_OS_ANDROID
    #include "platforms/android/android_controller.h"
#endif

#ifdef Q_OS_IOS
    #include "platforms/ios/iosLocalNetwork.h"
    #include "platforms/ios/iosQrScanner.h"
#endif

namespace
{
    Logger logger("DeviceTransferUiController");
}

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
    connect(m_deviceTransferController, &DeviceTransferController::incomingConnectionsChecked, this,
            [this](bool isAllowed) {
                setIncomingBlocked(!isAllowed);
                setCheckingIncoming(false);
            });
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

bool DeviceTransferUiController::isIncomingBlocked() const
{
    return m_isIncomingBlocked;
}

bool DeviceTransferUiController::isCheckingIncoming() const
{
    return m_isCheckingIncoming;
}

void DeviceTransferUiController::startReceiving()
{
    setIncomingBlocked(false);
    const amnezia::ErrorCode errorCode = m_deviceTransferController->startReceiving();
    setCheckingIncoming(errorCode == amnezia::ErrorCode::NoError
                        && m_deviceTransferController->checkIncomingConnections());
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
    setIncomingBlocked(false);
    setCheckingIncoming(false);
}

void DeviceTransferUiController::checkIncomingConnections()
{
    m_deviceTransferController->checkIncomingConnections();
}

void DeviceTransferUiController::openNetworkAccessSettings()
{
#ifdef Q_OS_MACOS
    const bool hasSystemSettings = QOperatingSystemVersion::current() >= QOperatingSystemVersion::MacOSVentura;
    QDesktopServices::openUrl(QUrl(
            hasSystemSettings ? QStringLiteral("x-apple.systempreferences:com.apple.Firewall-Settings.extension")
                              : QStringLiteral("x-apple.systempreferences:com.apple.preference.security?Firewall")));
#elif defined Q_OS_IOS
    iosLocalNetwork::openSettings();
#endif
}

void DeviceTransferUiController::startScanning(const QString &title, const QString &hint)
{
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
        logger.debug() << "scanned code is not a receive code," << QString::number(code.size()) << "chars";
        return false;
    }

    logger.info() << "scanned receive code: port" << transferCode->port << "addresses" << transferCode->addresses;

    m_scannedCode = transferCode;
    emit scannedDeviceNameChanged();
    emit codeScanned();
    return true;
}

void DeviceTransferUiController::send(const QString &serverId)
{
    if (!m_scannedCode) {
        emit sendFailed(amnezia::ErrorCode::DeviceTransferInvalidCodeError);
        return;
    }
    m_deviceTransferController->send(*m_scannedCode, { serverId });
}

void DeviceTransferUiController::cancelSending()
{
    m_deviceTransferController->cancelSending();
}

void DeviceTransferUiController::setIncomingBlocked(bool isBlocked)
{
    if (m_isIncomingBlocked == isBlocked) {
        return;
    }
    m_isIncomingBlocked = isBlocked;
    emit isIncomingBlockedChanged();
}

void DeviceTransferUiController::setCheckingIncoming(bool isChecking)
{
    if (m_isCheckingIncoming == isChecking) {
        return;
    }
    m_isCheckingIncoming = isChecking;
    emit isCheckingIncomingChanged();
}

void DeviceTransferUiController::reportUnreachable()
{
#if defined Q_OS_IOS
    if (m_scannedCode && !m_scannedCode->addresses.isEmpty()) {
        iosLocalNetwork::checkAccess(m_scannedCode->addresses.first(), m_scannedCode->port, [this](bool isDenied) {
            logger.info() << "local network access" << (isDenied ? "denied" : "not denied");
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
    logger.info() << "send finished, error" << QString::number(static_cast<int>(errorCode));
    switch (errorCode) {
    case amnezia::ErrorCode::NoError: emit sent(); break;
    case amnezia::ErrorCode::DeviceTransferUnreachableError: reportUnreachable(); break;
    case amnezia::ErrorCode::DeviceTransferRejectedError: emit deviceRejected(); break;
    default: emit sendFailed(errorCode); break;
    }
}

#if defined Q_OS_ANDROID
bool DeviceTransferUiController::decodeQrCode(const QString &code)
{
    if (!mInstance || !deviceTransfer::TransferCode::parse(code)) {
        return false;
    }
    QMetaObject::invokeMethod(mInstance, [code]() { mInstance->processScannedCode(code); }, Qt::QueuedConnection);
    return true;
}
#endif
