#include "xrayInstaller.h"

#include <QJsonDocument>

#include "core/utils/containerEnum.h"
#include "core/utils/containers/containerUtils.h"
#include "core/utils/protocolEnum.h"
#include "core/utils/protocolEnum.h"
#include "core/protocols/protocolUtils.h"
#include "core/utils/constants/configKeys.h"
#include "core/utils/constants/protocolConstants.h"
#include "core/utils/selfhosted/sshSession.h"
#include "core/configurators/xrayConfigurator.h"
#include "core/models/protocols/xrayProtocolConfig.h"
#include "core/models/protocols/xrayInbound.h"
#include "core/models/protocols/xrayPresets.h"
#include "logger.h"

namespace
{
    Logger logger("XrayInstaller");
}

using namespace amnezia;
using namespace ProtocolUtils;

XrayInstaller::XrayInstaller(QObject *parent)
    : InstallerBase(parent)
{
}

ErrorCode XrayInstaller::readServerConfig(DockerContainer container, const ServerCredentials &credentials,
                                          SshSession *sshSession, XrayServerConfig &serverConfig, QJsonArray &clients)
{
    ErrorCode errorCode = ErrorCode::NoError;

    QString currentConfig = sshSession->getTextFileFromContainer(
            container, credentials, amnezia::protocols::xray::serverConfigPath, errorCode);

    if (errorCode != ErrorCode::NoError) {
        return errorCode;
    }

    QJsonDocument doc = QJsonDocument::fromJson(currentConfig.toUtf8());
    if (doc.isNull() || !doc.isObject()) {
        logger.error() << "Failed to parse server config JSON";
        return ErrorCode::XrayServerConfigInvalid;
    }

    const QJsonObject inbound = xrayInbound::inboundFromServerJson(doc.object());
    if (!xrayInbound::applyTemplate(xrayInbound::format(xrayInbound::toTemplate(inbound)), serverConfig)) {
        logger.error() << "readServerConfig: cannot use the VLESS inbound from server.json";
        return ErrorCode::XrayServerConfigInvalid;
    }
    serverConfig.presetId = xrayPresets::matchBuiltin(serverConfig.inboundTemplate, serverConfig.site,
                                                      serverConfig.domain, serverConfig.port);
    clients = XrayServerConfig::clientsFromServerInboundJson(doc.object());

    logger.info() << "readServerConfig: preset"
                  << (serverConfig.presetId.isEmpty() ? QStringLiteral("custom") : serverConfig.presetId) << "port"
                  << serverConfig.port << "transport" << serverConfig.transport << "security" << serverConfig.security
                  << "clients" << QString::number(clients.size());
    return ErrorCode::NoError;
}

ErrorCode XrayInstaller::extractConfigFromContainer(DockerContainer container, const ServerCredentials &credentials,
                                                     SshSession* sshSession, ContainerConfig &config)
{
    auto *xrayConfig = config.getXrayProtocolConfig();
    if (!xrayConfig) {
        logger.error() << "No XrayProtocolConfig in ContainerConfig";
        return ErrorCode::InternalError;
    }

    QJsonArray clients;
    return readServerConfig(container, credentials, sshSession, xrayConfig->serverConfig, clients);
}
