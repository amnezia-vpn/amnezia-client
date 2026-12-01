#include "deviceTransferController.h"

#include "core/controllers/api/subscriptionController.h"
#include "core/controllers/selfhosted/exportController.h"
#include "core/controllers/selfhosted/importController.h"
#include "core/repositories/secureServersRepository.h"
#include "core/utils/deviceTransfer/deviceTransferPackage.h"
#include "core/utils/serverConfigUtils.h"
#include "logger.h"

using namespace amnezia;

namespace
{
    Logger logger("DeviceTransferController");

    QString errorCodeText(ErrorCode errorCode)
    {
        return QString::number(static_cast<int>(errorCode));
    }
}

DeviceTransferController::DeviceTransferController(SecureServersRepository *serversRepository,
                                                   ExportController *exportController, ImportController *importController,
                                                   SubscriptionController *subscriptionController, QObject *parent)
    : QObject(parent),
      m_serversRepository(serversRepository),
      m_exportController(exportController),
      m_importController(importController),
      m_subscriptionController(subscriptionController)
{
    connect(&m_receiver, &DeviceTransferReceiver::packageReceived, this, [this](const QStringList &configs) {
        logger.info() << "package received, importing" << configs.size() << "configs";
        m_receiver.stop();
        emit packageReceived();
        importConfigs(configs);
    });
    connect(&m_receiver, &DeviceTransferReceiver::incomingConnectionsChecked, this,
            &DeviceTransferController::incomingConnectionsChecked);
    connect(&m_sender, &DeviceTransferSender::finished, this, &DeviceTransferController::sendFinished);
}

ErrorCode DeviceTransferController::startReceiving()
{
    logger.info() << "start receiving";
    const QStringList addresses = deviceTransfer::localLanAddresses();
    if (addresses.isEmpty()) {
        m_receiver.stop();
        return ErrorCode::DeviceTransferNoLocalNetworkError;
    }
    if (!m_receiver.start(addresses, deviceTransfer::localDeviceName())) {
        logger.error() << "receiver failed to start";
        return ErrorCode::InternalError;
    }
    return ErrorCode::NoError;
}

void DeviceTransferController::stopReceiving()
{
    logger.info() << "stop receiving";
    m_receiver.stop();
}

bool DeviceTransferController::checkIncomingConnections()
{
#ifdef Q_OS_MACOS
    return m_receiver.checkIncomingConnections();
#else
    return false;
#endif
}

QString DeviceTransferController::receiveLink() const
{
    const deviceTransfer::TransferCode code = m_receiver.code();
    return code.port == 0 ? QString() : code.toLink();
}

void DeviceTransferController::send(const deviceTransfer::TransferCode &code, const QStringList &serverIds)
{
    logger.info() << "send" << serverIds.size() << "servers";
    QStringList configs;
    for (const QString &serverId : serverIds) {
        QString config;
        const ErrorCode errorCode = exportServerConfig(serverId, config);
        if (errorCode != ErrorCode::NoError) {
            logger.error() << "export failed, error" << errorCodeText(errorCode);
            emit sendFinished(errorCode);
            return;
        }
        logger.info() << "exported config of" << QString::number(config.size()) << "chars";
        configs.append(config);
    }

    const QByteArray sealedPackage = deviceTransfer::sealPackage(code.publicKey, configs);
    if (sealedPackage.isEmpty()) {
        logger.error() << "sealing the package failed";
        emit sendFinished(ErrorCode::InternalError);
        return;
    }

    m_sender.send(code, sealedPackage);
}

void DeviceTransferController::cancelSending()
{
    m_sender.cancel();
}

ErrorCode DeviceTransferController::exportServerConfig(const QString &serverId, QString &config)
{
    const serverConfigUtils::ConfigType kind = m_serversRepository->serverKind(serverId);
    logger.info() << "exporting server of config type" << QString::number(static_cast<int>(kind));

    if (serverConfigUtils::isApiV2Subscription(kind)) {
        return m_subscriptionController->prepareVpnKeyExport(serverId, config);
    }

    const ExportController::ExportResult result = kind == serverConfigUtils::ConfigType::SelfHostedAdmin
            ? m_exportController->generateFullAccessConfig(serverId)
            : m_exportController->generateServerConfig(serverId);
    config = result.config;
    return result.errorCode;
}

void DeviceTransferController::importConfigs(const QStringList &configs)
{
    for (const QString &config : configs) {
        const ImportController::ImportResult result = m_importController->extractConfigFromData(config);
        if (result.errorCode != ErrorCode::NoError) {
            logger.error() << "received config did not parse, error" << errorCodeText(result.errorCode);
            emit importFailed(result.errorCode);
            continue;
        }
        logger.info() << "importing received config";
        m_importController->importConfig(result.config);
    }
}
