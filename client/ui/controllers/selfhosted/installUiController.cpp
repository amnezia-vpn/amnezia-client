#include "installUiController.h"

#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <utility>

#include "core/utils/api/apiUtils.h"
#include "core/controllers/selfhosted/installController.h"
#include "core/controllers/connectionController.h"
#include "core/utils/networkUtilities.h"
#include "core/utils/errorStrings.h"
#include "core/utils/protocolEnum.h"
#include "core/protocols/protocolUtils.h"
#include "core/utils/constants/configKeys.h"
#include "core/utils/constants/protocolConstants.h"
#include "ui/models/protocols/awgConfigModel.h"
#include "ui/models/protocols/wireguardConfigModel.h"
#include "ui/models/protocols/openvpnConfigModel.h"
#include "ui/models/protocols/xraySettingsModel.h"
#ifdef Q_OS_WINDOWS
#include "ui/models/protocols/ikev2ConfigModel.h"
#endif
#include "ui/models/services/sftpConfigModel.h"
#include "ui/models/services/socks5ProxyConfigModel.h"
#include "ui/models/services/torConfigModel.h"
#include "core/utils/utilities.h"
#include "core/models/containerConfig.h"
#include "core/models/protocols/awgProtocolConfig.h"
#include "core/models/protocols/wireGuardProtocolConfig.h"
#include "core/models/protocols/openVpnProtocolConfig.h"
#include "core/models/protocols/xrayProtocolConfig.h"

namespace
{
    QString domainCheckError(InstallController::DomainCheckResult result)
    {
        using Result = InstallController::DomainCheckResult;
        switch (result) {
        case Result::PointsToServer: return {};
        case Result::PointsToCloudflare:
            return InstallUiController::tr("The domain points to Cloudflare, not to this server. "
                                           "Turn off the proxy for it in the Cloudflare dashboard");
        case Result::PointsElsewhere:
            return InstallUiController::tr("The domain points to another address, not to this server. "
                                           "Change its DNS record");
        case Result::NotFound:
            return InstallUiController::tr("Domain not found. Check the spelling and the DNS record");
        case Result::InvalidName: return InstallUiController::tr("Enter a valid domain name");
        case Result::Failed:
            return InstallUiController::tr("Could not check the domain. Check your internet connection");
        }
        return {};
    }
}

InstallUiController::InstallUiController(InstallController *installController,
                                         ServersController *serversController,
                                         SettingsController *settingsController,
                                         ProtocolsModel *protocolsModel,
                                         UsersController *usersController,
                                         AwgConfigModel *awgConfigModel,
                                         WireGuardConfigModel *wireGuardConfigModel,
                                         OpenVpnConfigModel *openVpnConfigModel,
                                         XraySettingsModel *xraySettingsModel,
                                         TorConfigModel *torConfigModel,
#ifdef Q_OS_WINDOWS
                                         Ikev2ConfigModel *ikev2ConfigModel,
#endif
                                         SftpConfigModel *sftpConfigModel,
                                         Socks5ProxyConfigModel *socks5ConfigModel,
                                         MtProxyConfigModel* mtConfigModel,
                                         TelemtConfigModel *telemtConfigModel,
                                         TProxyConfigModel *tProxyConfigModel,
                                         ConnectionController *connectionController,
                                         QObject *parent)
    : QObject(parent),
      m_installController(installController),
      m_serversController(serversController),
      m_settingsController(settingsController),
      m_protocolModel(protocolsModel),
      m_usersController(usersController),
      m_awgConfigModel(awgConfigModel),
      m_wireGuardConfigModel(wireGuardConfigModel),
      m_openVpnConfigModel(openVpnConfigModel),
      m_xraySettingsModel(xraySettingsModel),
      m_torConfigModel(torConfigModel),
#ifdef Q_OS_WINDOWS
      m_ikev2ConfigModel(ikev2ConfigModel),
#endif
      m_sftpConfigModel(sftpConfigModel),
      m_socks5ConfigModel(socks5ConfigModel),
      m_mtProxyConfigModel(mtConfigModel),
      m_telemtConfigModel(telemtConfigModel),
      m_tProxyConfigModel(tProxyConfigModel),
      m_connectionController(connectionController)
{
    connect(m_installController, &InstallController::configValidated, this, &InstallUiController::configValidated);
    connect(m_installController, &InstallController::validationErrorOccurred, this, &InstallUiController::installationErrorOccurred);
    connect(m_installController, &InstallController::domainChecked, this,
            [this](const QString &domain, InstallController::DomainCheckResult result) {
                emit domainChecked(domain, domainCheckError(result));
            });
}

InstallUiController::~InstallUiController()
{
}

void InstallUiController::install(DockerContainer container, int port, TransportProto transportProto, const QString &serverId)
{
    if (container == DockerContainer::TProxy && m_tProxyConfigModel) {
        m_installController->setTProxyInstallHints(m_tProxyConfigModel->getHostname(),
                                                   m_tProxyConfigModel->getAcmeEmail());
    }

    const bool isNewServer = serverId.isEmpty();
    
    ServerCredentials serverCredentials;
    if (isNewServer) {
        serverCredentials = m_processedServerCredentials;
    } else {
        serverCredentials = m_serversController->getServerCredentials(serverId);
        m_processedServerCredentials = ServerCredentials();
    }

    QString finishMessage;
    ErrorCode errorCode;

    if (isNewServer) {
        int existingServerIndex = -1;
        if (m_installController->isServerAlreadyExists(serverCredentials, existingServerIndex)) {
            emit serverAlreadyExists(existingServerIndex);
            return;
        }

        bool wasContainerInstalled = false;
        errorCode = m_installController->installServer(serverCredentials, container, port, transportProto, wasContainerInstalled);
        if (errorCode) {
            emit installationErrorOccurred(errorCode);
            return;
        }

        const QString newServerId = m_serversController->getServerId(m_serversController->getServersCount() - 1);
        const auto admin = m_serversController->selfHostedAdminConfig(newServerId);
        if (!admin.has_value()) {
            emit installationErrorOccurred(ErrorCode::InternalError);
            return;
        }
        QMap<DockerContainer, ContainerConfig> containers = admin->containers;
        int containersCount = containers.size();

        if (wasContainerInstalled) {
            finishMessage = tr("%1 installed successfully. ").arg(ContainerUtils::containerHumanNames().value(container));
        } else {
            finishMessage = tr("%1 is already installed on the server. ").arg(ContainerUtils::containerHumanNames().value(container));
        }

        if (containersCount > 1) {
            finishMessage += tr("\nAdded containers that were already installed on the server");
        }

        if (!m_connectionController->isConnected()) {
            m_serversController->setDefaultServer(newServerId);
        }

        emit installServerFinished(finishMessage);
    } else {
        const auto adminBefore = m_serversController->selfHostedAdminConfig(serverId);
        if (!adminBefore.has_value()) {
            emit installationErrorOccurred(ErrorCode::InternalError);
            return;
        }
        QMap<DockerContainer, ContainerConfig> containers = adminBefore->containers;
        int containersCount = containers.size();

        bool wasContainerInstalled = false;
        errorCode = m_installController->installContainer(serverId, container, port, transportProto,
                                                          wasContainerInstalled);
        if (errorCode) {
            emit installationErrorOccurred(errorCode);
            return;
        }

        const auto adminAfter = m_serversController->selfHostedAdminConfig(serverId);
        if (!adminAfter.has_value()) {
            emit installationErrorOccurred(ErrorCode::InternalError);
            return;
        }
        QMap<DockerContainer, ContainerConfig> newContainers = adminAfter->containers;
        int newContainersCount = newContainers.size();

        bool hasNewContainers = (newContainersCount - containersCount) > (wasContainerInstalled ? 1 : 0);

        if (wasContainerInstalled) {
            finishMessage = tr("%1 installed successfully. ").arg(ContainerUtils::containerHumanNames().value(container));
        } else {
            finishMessage = tr("%1 is already installed on the server. ").arg(ContainerUtils::containerHumanNames().value(container));
        }

        if (hasNewContainers) {
            finishMessage += tr("\nAlready installed containers were found on the server. "
                                "All installed containers have been added to the application");
        }

        const bool isServiceInstall = ContainerUtils::containerService(container) == ServiceType::Other;
        if (!m_connectionController->isConnected() && !isServiceInstall) {
            m_serversController->setDefaultContainer(serverId, container);
        }

        emit installContainerFinished(finishMessage, isServiceInstall);
    }
}

void InstallUiController::scanServerForInstalledContainers(const QString &serverId)
{
    const auto serverBefore = m_serversController->selfHostedAdminConfig(serverId);
    if (!serverBefore.has_value()) {
        emit installationErrorOccurred(ErrorCode::InternalError);
        return;
    }
    QMap<DockerContainer, ContainerConfig> containersBefore = serverBefore->containers;
    int containersCountBefore = containersBefore.size();

    ErrorCode errorCode = m_installController->scanServerForInstalledContainers(serverId);

    if (errorCode == ErrorCode::NoError) {
        const auto serverAfter = m_serversController->selfHostedAdminConfig(serverId);
        if (!serverAfter.has_value()) {
            emit installationErrorOccurred(ErrorCode::InternalError);
            return;
        }
        QMap<DockerContainer, ContainerConfig> containersAfter = serverAfter->containers;
        int containersCountAfter = containersAfter.size();

        bool isInstalledContainerAdded = containersCountAfter > containersCountBefore;
        emit scanServerFinished(isInstalledContainerAdded);
        return;
    }

    emit installationErrorOccurred(errorCode);
}

bool InstallUiController::buildContainerConfigFromModel(int containerIndex, int protocolIndex, ContainerConfig &containerConfig)
{
    DockerContainer container = static_cast<DockerContainer>(containerIndex);
    Proto protocolType = static_cast<Proto>(protocolIndex);

    containerConfig.container = container;

    switch (protocolType) {
    case Proto::Awg: {
        containerConfig.protocolConfig = m_awgConfigModel->getProtocolConfig();
        break;
    }
    case Proto::WireGuard: {
        containerConfig.protocolConfig = m_wireGuardConfigModel->getProtocolConfig();
        break;
    }
    case Proto::OpenVpn: {
        containerConfig.protocolConfig = m_openVpnConfigModel->getProtocolConfig();
        break;
    }
    case Proto::Xray:
    case Proto::SSXray: {
        containerConfig.protocolConfig = m_xraySettingsModel->getProtocolConfig();
        break;
    }
    case Proto::TorWebSite: {
        containerConfig.protocolConfig = m_torConfigModel->getProtocolConfig();
        break;
    }
    case Proto::Sftp: {
        containerConfig.protocolConfig = m_sftpConfigModel->getProtocolConfig();
        break;
    }
    case Proto::Socks5Proxy: {
        containerConfig.protocolConfig = m_socks5ConfigModel->getProtocolConfig();
        break;
    }
    case Proto::MtProxy: {
        containerConfig.protocolConfig = m_mtProxyConfigModel->getProtocolConfig();
        break;
    }
    case Proto::Telemt: {
        containerConfig.protocolConfig = m_telemtConfigModel->getProtocolConfig();
        break;
    }
    case Proto::TProxy: {
        containerConfig.protocolConfig = m_tProxyConfigModel->getProtocolConfig();
        break;
    }
#ifdef Q_OS_WINDOWS
    case Proto::Ikev2: {
        containerConfig.protocolConfig = m_ikev2ConfigModel->getProtocolConfig();
        break;
    }
#endif
    default:
        return false;
    }
    return true;
}

void InstallUiController::updateClientConfig(const QString &serverId, int containerIndex, int protocolIndex, bool closePage)
{
    DockerContainer container = static_cast<DockerContainer>(containerIndex);
    Proto protocolType = static_cast<Proto>(protocolIndex);

    ContainerConfig containerConfig;
    if (!buildContainerConfigFromModel(containerIndex, protocolIndex, containerConfig)) {
        return;
    }

    ErrorCode errorCode = m_installController->updateClientConfig(serverId, container, containerConfig);

    if (errorCode == ErrorCode::NoError) {
        ContainerConfig updatedConfig = m_serversController->getContainerConfig(serverId, container);
        m_protocolModel->updateModel(updatedConfig);
        updateProtocolConfigModel(serverId, static_cast<int>(container), static_cast<int>(protocolType));
        emit updateContainerFinished(tr("Settings updated successfully"), closePage);
        return;
    }

    emit installationErrorOccurred(errorCode);
}

void InstallUiController::updateServerConfig(const QString &serverId, int containerIndex, int protocolIndex, bool closePage,
                                             bool acceptXrayKeyLoss)
{
    DockerContainer container = static_cast<DockerContainer>(containerIndex);
    Proto protocolType = static_cast<Proto>(protocolIndex);

    if (protocolType == Proto::Xray || protocolType == Proto::SSXray) {
        const QStringList errs = m_xraySettingsModel->validationErrors();
        if (!errs.isEmpty()) {
            emit installationErrorOccurred(ErrorCode::XrayServerConfigInvalid);
            return;
        }
    }

    ContainerConfig containerConfig;
    if (!buildContainerConfigFromModel(containerIndex, protocolIndex, containerConfig)) {
        return;
    }
    ContainerConfig oldContainerConfig = m_serversController->getContainerConfig(serverId, container);
    const bool touchesXrayServer = container == DockerContainer::Xray && m_xraySettingsModel->touchesServer();
    const bool recreateXray = touchesXrayServer && m_xrayServerUnreadable;
    if (touchesXrayServer && m_xrayServerState.settingsDiffer) {
        oldContainerConfig = m_xrayServerState.containerConfig;
    }

    const bool asyncUpdate = container == DockerContainer::MtProxy || container == DockerContainer::Telemt
            || container == DockerContainer::TProxy
            || container == DockerContainer::Xray || container == DockerContainer::SSXray;


    if (asyncUpdate) {
        if (m_serverConfigUpdateInProgress) {
            return;
        }
        m_serverConfigUpdateInProgress = true;

        const bool emitBusy = container == DockerContainer::MtProxy || container == DockerContainer::Telemt
                || container == DockerContainer::TProxy;
        if (emitBusy)
            emit serverIsBusy(true);
        auto *watcher = new QFutureWatcher<ErrorCode>(this);
        const Proto protocolTypeCopy = protocolType;
        QObject::connect(watcher, &QFutureWatcher<ErrorCode>::finished, this,
                         [this, watcher, serverId, container, closePage, protocolTypeCopy, emitBusy]() {
                             const ErrorCode errorCode = watcher->result();
                             watcher->deleteLater();
                             m_serverConfigUpdateInProgress = false;
                             if (emitBusy)
                                 emit serverIsBusy(false);

                             if (errorCode == ErrorCode::NoError) {
                                 const ContainerConfig updatedConfig =
                                         m_serversController->getContainerConfig(serverId, container);
                                 m_protocolModel->updateModel(updatedConfig);
                                 updateProtocolConfigModel(serverId, static_cast<int>(container), static_cast<int>(protocolTypeCopy));
                                 emit updateContainerFinished(tr("Settings updated successfully"), closePage);
                             } else if (errorCode == ErrorCode::XrayKeyMigrationNeedsConfirm) {
                                 emit xrayKeyMigrationNeedsConfirm(errorString(errorCode));
                             } else {
                                 emit installationErrorOccurred(errorCode);
                             }
                         });

        ContainerConfig newConfigCopy = containerConfig;
        ContainerConfig oldConfigCopy = oldContainerConfig;
        InstallController *installController = m_installController;
        QFuture<ErrorCode> future =
                QtConcurrent::run([installController, serverId, container, oldConfigCopy,
                                   newConfigCopy, acceptXrayKeyLoss, recreateXray]() mutable -> ErrorCode {
                    return installController->updateServerConfig(serverId, container, oldConfigCopy, newConfigCopy,
                                                                 acceptXrayKeyLoss, recreateXray);
                });
        watcher->setFuture(future);
        return;
    }

    ErrorCode errorCode = m_installController->updateServerConfig(serverId, container, oldContainerConfig, containerConfig, acceptXrayKeyLoss);

    if (errorCode == ErrorCode::NoError) {
        ContainerConfig updatedConfig = m_serversController->getContainerConfig(serverId, container);
        m_protocolModel->updateModel(updatedConfig);
        updateProtocolConfigModel(serverId, static_cast<int>(container), static_cast<int>(protocolType));
        emit updateContainerFinished(tr("Settings updated successfully"), closePage);
        return;
    }

    emit installationErrorOccurred(errorCode);
}

void InstallUiController::checkXrayServer(const QString &serverId, int containerIndex)
{
    m_xrayServerState = {};
    m_xrayServerUnreadable = false;

    using CheckResult = std::pair<ErrorCode, InstallController::XrayServerState>;
    const DockerContainer container = static_cast<DockerContainer>(containerIndex);
    InstallController *installController = m_installController;
    auto *watcher = new QFutureWatcher<CheckResult>(this);
    QObject::connect(watcher, &QFutureWatcher<CheckResult>::finished, this, [this, watcher]() {
        const auto [errorCode, state] = watcher->result();
        watcher->deleteLater();

        if (errorCode == ErrorCode::XrayServerConfigInvalid) {
            m_xrayServerUnreadable = true;
            emit xrayServerUnreadable();
            return;
        }
        if (errorCode != ErrorCode::NoError) {
            emit installationErrorOccurred(errorCode);
            return;
        }
        m_xrayServerState = state;
        emit xrayServerChecked(state.settingsDiffer, state.peopleWithAccess);
    });
    watcher->setFuture(QtConcurrent::run([installController, serverId, container]() -> CheckResult {
        InstallController::XrayServerState state;
        const ErrorCode errorCode = installController->readXrayServerState(serverId, container, state);
        return { errorCode, state };
    }));
}

void InstallUiController::takeXrayServerConfig(const QString &serverId, int containerIndex)
{
    if (m_serverConfigUpdateInProgress) {
        return;
    }
    m_serverConfigUpdateInProgress = true;

    const DockerContainer container = static_cast<DockerContainer>(containerIndex);
    InstallController *installController = m_installController;
    auto *watcher = new QFutureWatcher<ErrorCode>(this);
    QObject::connect(watcher, &QFutureWatcher<ErrorCode>::finished, this, [this, watcher, serverId, container]() {
        const ErrorCode errorCode = watcher->result();
        watcher->deleteLater();
        m_serverConfigUpdateInProgress = false;

        if (errorCode != ErrorCode::NoError) {
            emit installationErrorOccurred(errorCode);
            return;
        }
        m_protocolModel->updateModel(m_serversController->getContainerConfig(serverId, container));
        updateProtocolConfigModel(serverId, static_cast<int>(container), static_cast<int>(Proto::Xray));
        emit updateContainerFinished(tr("Settings updated successfully"), false);
    });
    watcher->setFuture(QtConcurrent::run(
            [installController, serverId, container, serverConfig = m_xrayServerState.containerConfig]() -> ErrorCode {
                return installController->takeXrayServerConfig(serverId, container, serverConfig);
            }));
}

void InstallUiController::setContainerEnabled(const QString &serverId, int containerIndex, bool enabled)
{
    const DockerContainer container = static_cast<DockerContainer>(containerIndex);
    if (container != DockerContainer::MtProxy && container != DockerContainer::Telemt
            && container != DockerContainer::TProxy) {
        return;
    }

    emit serverIsBusy(true);

    InstallController *installController = m_installController;
    auto *watcher = new QFutureWatcher<ErrorCode>(this);
    QObject::connect(watcher, &QFutureWatcher<ErrorCode>::finished, this,
                     [this, watcher, serverId, container, enabled]() {
                         const ErrorCode errorCode = watcher->result();
                         watcher->deleteLater();
                         emit serverIsBusy(false);

                         if (errorCode == ErrorCode::NoError) {
                             const ContainerConfig currentConfig = m_serversController->getContainerConfig(serverId, container);
                             m_protocolModel->updateModel(currentConfig);
                             emit setContainerEnabledFinished(enabled);
                             return;
                         }
                         emit installationErrorOccurred(errorCode);
                     });
    QFuture<ErrorCode> future = QtConcurrent::run([installController, serverId, container, enabled]() -> ErrorCode {
        return installController->setDockerContainerEnabledState(serverId, container, enabled);
    });
    watcher->setFuture(future);
}

void InstallUiController::refreshContainerStatus(const QString &serverId, int containerIndex)
{
    const DockerContainer container = static_cast<DockerContainer>(containerIndex);
    if (container != DockerContainer::MtProxy && container != DockerContainer::Telemt
            && container != DockerContainer::TProxy) {
        return;
    }

    using StatusResult = std::pair<int, int>; // {status, errorCode}
    InstallController *installController = m_installController;
    auto *watcher = new QFutureWatcher<StatusResult>(this);
    QObject::connect(watcher, &QFutureWatcher<StatusResult>::finished, this, [this, watcher]() {
        const StatusResult result = watcher->result();
        watcher->deleteLater();
        emit containerStatusRefreshed(result.first, result.second);
    });
    QFuture<StatusResult> future = QtConcurrent::run([installController, serverId, container]() -> StatusResult {
        int status = 3;
        const ErrorCode errorCode = installController->queryDockerContainerStatus(serverId, container, status);
        if (errorCode != ErrorCode::NoError) {
            return { 3, static_cast<int>(errorCode) };
        }
        return { status, static_cast<int>(ErrorCode::NoError) };
    });
    watcher->setFuture(future);
}

void InstallUiController::refreshContainerDiagnostics(const QString &serverId, int containerIndex, int port)
{
    const DockerContainer container = static_cast<DockerContainer>(containerIndex);
    if (container != DockerContainer::MtProxy && container != DockerContainer::Telemt) {
        return;
    }

    using DiagResult = std::pair<bool, MtProxyContainerDiagnostics>;
    InstallController *installController = m_installController;
    auto *watcher = new QFutureWatcher<DiagResult>(this);
    QObject::connect(watcher, &QFutureWatcher<DiagResult>::finished, this, [this, watcher]() {
        const DiagResult result = watcher->result();
        watcher->deleteLater();
        if (!result.first) {
            emit containerDiagnosticsRefreshed(false, false, -1, QString(), QString());
            return;
        }
        const MtProxyContainerDiagnostics &diag = result.second;
        emit containerDiagnosticsRefreshed(diag.portReachable, diag.upstreamReachable, diag.clientsConnected,
                                           diag.lastConfigRefresh, diag.statsEndpoint);
    });
    QFuture<DiagResult> future =
            QtConcurrent::run([installController, serverId, container, port]() -> DiagResult {
                MtProxyContainerDiagnostics diag;
                const ErrorCode errorCode = installController->queryMtProxyDiagnostics(serverId, container, port, diag);
                return { errorCode == ErrorCode::NoError, diag };
            });
    watcher->setFuture(future);
}

void InstallUiController::fetchContainerSecret(const QString &serverId, int containerIndex)
{
    const DockerContainer container = static_cast<DockerContainer>(containerIndex);
    if (container != DockerContainer::MtProxy && container != DockerContainer::Telemt
            && container != DockerContainer::TProxy) {
        return;
    }

    InstallController *installController = m_installController;
    auto *watcher = new QFutureWatcher<QString>(this);
    QObject::connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher]() {
        const QString secret = watcher->result();
        watcher->deleteLater();
        emit containerSecretFetched(secret);
    });
    QFuture<QString> future = QtConcurrent::run([installController, serverId, container]() -> QString {
        return installController->fetchDockerContainerSecret(serverId, container);
    });
    watcher->setFuture(future);
}

void InstallUiController::rebootServer(const QString &serverId)
{
    const QString serverName = m_serversController->notificationDisplayName(serverId);

    const auto errorCode = m_installController->rebootServer(serverId);
    if (errorCode == ErrorCode::NoError) {
        emit rebootServerFinished(tr("Server '%1' was rebooted").arg(serverName));
    } else {
        emit installationErrorOccurred(errorCode);
    }
}

void InstallUiController::updateServerPackages(const QString &serverId)
{
    const QString serverName = m_serversController->notificationDisplayName(serverId);

    const auto errorCode = m_installController->updateServerPackages(serverId);
    if (errorCode == ErrorCode::NoError) {
        emit updateServerPackagesFinished(tr("Packages on server '%1' were updated").arg(serverName));
    } else {
        emit installationErrorOccurred(errorCode);
    }
}

void InstallUiController::removeServer(const QString &serverId)
{
    if (serverId.isEmpty()) {
        return;
    }
    const QString serverName = m_serversController->notificationDisplayName(serverId);

    m_serversController->removeServer(serverId);
    emit removeServerFinished(tr("Server '%1' was removed").arg(serverName));
}

void InstallUiController::removeAllContainers(const QString &serverId)
{
    const QString serverName = m_serversController->notificationDisplayName(serverId);

    ErrorCode errorCode = m_installController->removeAllContainers(serverId);
    if (errorCode == ErrorCode::NoError) {
        emit removeAllContainersFinished(tr("All containers from server '%1' have been removed").arg(serverName));
        return;
    }
    emit installationErrorOccurred(errorCode);
}

void InstallUiController::removeContainer(const QString &serverId, int containerIndex)
{
    const QString serverName = m_serversController->notificationDisplayName(serverId);

    DockerContainer container = static_cast<DockerContainer>(containerIndex);
    QString containerName = ContainerUtils::containerHumanNames().value(container);

    const bool asyncRemove = container == DockerContainer::Xray || container == DockerContainer::SSXray;

    if (asyncRemove) {
        emit serverIsBusy(true);
        auto *watcher = new QFutureWatcher<ErrorCode>(this);
        QObject::connect(watcher, &QFutureWatcher<ErrorCode>::finished, this,
                         [this, watcher, serverId, container, containerName, serverName]() {
                             const ErrorCode errorCode = watcher->result();
                             watcher->deleteLater();
                             emit serverIsBusy(false);

                             if (errorCode == ErrorCode::NoError) {
                                 emit removeContainerFinished(
                                         tr("%1 has been removed from the server '%2'").arg(containerName, serverName));
                             } else {
                                 emit installationErrorOccurred(errorCode);
                             }
                         });

        InstallController *installController = m_installController;
        QFuture<ErrorCode> future = QtConcurrent::run(
                [installController, serverId, container]() -> ErrorCode {
                    return installController->removeContainer(serverId, container);
                });
        watcher->setFuture(future);
        return;
    }

    ErrorCode errorCode = m_installController->removeContainer(serverId, container);
    if (errorCode == ErrorCode::NoError) {

        emit removeContainerFinished(tr("%1 has been removed from the server '%2'").arg(containerName, serverName));
        return;
    }
    emit installationErrorOccurred(errorCode);
}

void InstallUiController::clearCachedProfile(const QString &serverId, int containerIndex)
{
    DockerContainer container = static_cast<DockerContainer>(containerIndex);
    if (ContainerUtils::containerService(container) == ServiceType::Other) {
        return;
    }

    m_installController->clearCachedProfile(serverId, container);

    emit cachedProfileCleared(tr("%1 cached profile cleared").arg(ContainerUtils::containerHumanNames().value(container)));
    ContainerConfig updatedConfig = m_serversController->getContainerConfig(serverId, container);
    m_protocolModel->updateModel(updatedConfig);
}

QRegularExpression InstallUiController::ipAddressRegExp()
{
    return NetworkUtilities::ipAddressRegExp();
}

void InstallUiController::clearProcessedServerCredentials()
{
    m_processedServerCredentials = ServerCredentials();
}

void InstallUiController::setProcessedServerCredentials(const QString &hostName, const QString &userName, const QString &secretData)
{
    m_processedServerCredentials.hostName = hostName;
    if (m_processedServerCredentials.hostName.contains(":")) {
        m_processedServerCredentials.port = m_processedServerCredentials.hostName.split(":").at(1).toInt();
        m_processedServerCredentials.hostName = m_processedServerCredentials.hostName.split(":").at(0);
    }
    m_processedServerCredentials.userName = userName;
    m_processedServerCredentials.secretData = secretData;
}

void InstallUiController::mountSftpDrive(const QString &serverId, const QString &port, const QString &password, const QString &username)
{
    ServerCredentials serverCredentials = m_serversController->getServerCredentials(serverId);
    ErrorCode errorCode = m_installController->mountSftpDrive(serverCredentials, port, password, username);
    if (errorCode != ErrorCode::NoError) {
        emit installationErrorOccurred(errorCode);
    }
}

bool InstallUiController::checkSshConnection()
{
    m_privateKeyPassphrase = "";

    auto passphraseCallback = [this]() {
        emit passphraseRequestStarted();
        QEventLoop loop;
        QObject::connect(this, &InstallUiController::passphraseRequestFinished, &loop, &QEventLoop::quit);
        loop.exec();
        return m_privateKeyPassphrase;
    };

    QString output;
    ErrorCode errorCode = m_installController->checkSshConnection(m_processedServerCredentials, output, passphraseCallback);

    if (errorCode != ErrorCode::NoError) {
        emit installationErrorOccurred(errorCode);
        return false;
    } else {
        if (output.contains(tr("Please login as the user"))) {
            output.replace("\n", "");
            emit wrongInstallationUser(output);
            return false;
        }
    }
    return true;
}

void InstallUiController::setEncryptedPassphrase(QString passphrase)
{
    m_privateKeyPassphrase = passphrase;
    emit passphraseRequestFinished();
}

void InstallUiController::addEmptyServer()
{
    m_installController->addEmptyServer(m_processedServerCredentials);
    if (!m_connectionController->isConnected()) {
        const QString newServerId = m_serversController->getServerId(m_serversController->getServersCount() - 1);
        if (!newServerId.isEmpty()) {
            m_serversController->setDefaultServer(newServerId);
        }
    }
    emit installServerFinished(tr("Server added successfully"));
}

void InstallUiController::checkDomain(const QString &serverId, const QString &domain)
{
    m_installController->checkDomain(serverId, domain);
}

void InstallUiController::validateConfig()
{
    const QString serverId = m_serversController->getDefaultServerId();
    if (serverId.isEmpty()) {
        emit configValidated(false);
        return;
    }
    m_installController->validateConfig(serverId);
}

void InstallUiController::updateProtocols(const QString &serverId, int containerIndex)
{
    DockerContainer container = static_cast<DockerContainer>(containerIndex);
    ContainerConfig containerConfig = m_serversController->getContainerConfig(serverId, container);
    containerConfig.container = container;
    m_protocolModel->updateModel(containerConfig);
}

void InstallUiController::openServerSettings(const QString &serverId, int containerIndex, int protocolIndex)
{
    updateProtocolConfigModel(serverId, containerIndex, protocolIndex);
}

void InstallUiController::openClientSettings(const QString &serverId, int containerIndex, int protocolIndex)
{
    updateProtocolConfigModel(serverId, containerIndex, protocolIndex);
}

int InstallUiController::defaultPort(int protocolIndex)
{
    Proto proto = static_cast<Proto>(protocolIndex);
    return ProtocolUtils::defaultPort(proto);
}

int InstallUiController::getPortForInstall(int protocolIndex)
{
    Proto proto = static_cast<Proto>(protocolIndex);
    return ProtocolUtils::getPortForInstall(proto);
}

int InstallUiController::defaultTransportProto(int protocolIndex)
{
    Proto proto = static_cast<Proto>(protocolIndex);
    return static_cast<int>(ProtocolUtils::defaultTransportProto(proto));
}

bool InstallUiController::defaultPortChangeable(int protocolIndex)
{
    Proto proto = static_cast<Proto>(protocolIndex);
    return ProtocolUtils::defaultPortChangeable(proto);
}

bool InstallUiController::defaultTransportProtoChangeable(int protocolIndex)
{
    Proto proto = static_cast<Proto>(protocolIndex);
    return ProtocolUtils::defaultTransportProtoChangeable(proto);
}

void InstallUiController::updateProtocolConfigModel(const QString &serverId, int containerIndex, int protocolIndex)
{
    DockerContainer container = static_cast<DockerContainer>(containerIndex);
    ContainerConfig containerConfig = m_serversController->getContainerConfig(serverId, container);
    containerConfig.container = container;
    Proto protocolType = static_cast<Proto>(protocolIndex);

    auto updateIfPresent = [&](auto* model, auto* config) {
        if (model && config) model->updateModel(container, *config);
    };

    switch (protocolType) {
    case Proto::Awg: updateIfPresent(m_awgConfigModel, containerConfig.getAwgProtocolConfig()); break;
    case Proto::WireGuard: updateIfPresent(m_wireGuardConfigModel, containerConfig.getWireGuardProtocolConfig()); break;
    case Proto::OpenVpn: updateIfPresent(m_openVpnConfigModel, containerConfig.getOpenVpnProtocolConfig()); break;
    case Proto::Xray:
    case Proto::SSXray: updateIfPresent(m_xraySettingsModel, containerConfig.getXrayProtocolConfig()); break;
    case Proto::TorWebSite: updateIfPresent(m_torConfigModel, containerConfig.getTorProtocolConfig()); break;
    case Proto::Sftp: updateIfPresent(m_sftpConfigModel, containerConfig.getSftpProtocolConfig()); break;
    case Proto::Socks5Proxy: updateIfPresent(m_socks5ConfigModel, containerConfig.getSocks5ProxyProtocolConfig()); break;
    case Proto::MtProxy: updateIfPresent(m_mtProxyConfigModel, containerConfig.getMtProxyProtocolConfig()); break;
    case Proto::Telemt: updateIfPresent(m_telemtConfigModel, containerConfig.getTelemtProtocolConfig()); break;
    case Proto::TProxy: updateIfPresent(m_tProxyConfigModel, containerConfig.getTProxyProtocolConfig()); break;
#ifdef Q_OS_WINDOWS
    case Proto::Ikev2: updateIfPresent(m_ikev2ConfigModel, containerConfig.getIkev2ProtocolConfig()); break;
#endif
    default: break;
    }
}
