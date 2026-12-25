#ifndef INSTALLUICONTROLLER_H
#define INSTALLUICONTROLLER_H

#include <QObject>
#include <QProcess>

#include "core/utils/containerEnum.h"
#include "core/utils/containers/containerUtils.h"
#include "core/utils/protocolEnum.h"
#include "core/controllers/serversController.h"
#include "core/controllers/settingsController.h"
#include "core/controllers/connectionController.h"
#include "core/controllers/selfhosted/usersController.h"
#include "core/controllers/selfhosted/installController.h"
#include "core/utils/errorCodes.h"
#include "core/utils/routeModes.h"
#include "core/utils/commonStructs.h"
#include "core/models/containerConfig.h"
#include "ui/models/protocolsModel.h"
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
#include "core/models/protocols/sftpProtocolConfig.h"
#include "core/models/protocols/socks5ProxyProtocolConfig.h"
#include "ui/models/services/mtProxyConfigModel.h"
#include "ui/models/services/telemtConfigModel.h"
#include "ui/models/services/tProxyConfigModel.h"

class InstallUiController : public QObject
{
    Q_OBJECT
public:
    explicit InstallUiController(InstallController* installController,
                               ServersController* serversController,
                               SettingsController* settingsController,
                               ProtocolsModel* protocolsModel,
                               UsersController* usersController,
                               AwgConfigModel* awgConfigModel,
                               WireGuardConfigModel* wireGuardConfigModel,
                               OpenVpnConfigModel* openVpnConfigModel,
                               XraySettingsModel* xraySettingsModel,
                               TorConfigModel* torConfigModel,
#ifdef Q_OS_WINDOWS
                               Ikev2ConfigModel* ikev2ConfigModel,
#endif
                               SftpConfigModel* sftpConfigModel,
                               Socks5ProxyConfigModel* socks5ConfigModel,
                               MtProxyConfigModel* mtConfigModel,
                               TelemtConfigModel* telemtConfigModel,
                               TProxyConfigModel* tProxyConfigModel,
                               ConnectionController* connectionController,
                               QObject *parent = nullptr);
    ~InstallUiController();

public slots:
    void install(DockerContainer container, int port, TransportProto transportProto, const QString &serverId);
    void setProcessedServerCredentials(const QString &hostName, const QString &userName, const QString &secretData);
    void clearProcessedServerCredentials();

    void scanServerForInstalledContainers(const QString &serverId);

    void updateServerConfig(const QString &serverId, int containerIndex, int protocolIndex, bool closePage = true,
                            bool acceptXrayKeyLoss = false);
    void updateClientConfig(const QString &serverId, int containerIndex, int protocolIndex, bool closePage = true);

    void checkXrayServer(const QString &serverId, int containerIndex);
    void takeXrayServerConfig(const QString &serverId, int containerIndex);

    void removeServer(const QString &serverId);
    void rebootServer(const QString &serverId);
    void updateServerPackages(const QString &serverId);
    void removeAllContainers(const QString &serverId);
    void removeContainer(const QString &serverId, int containerIndex);
    void setContainerEnabled(const QString &serverId, int containerIndex, bool enabled);
    void refreshContainerStatus(const QString &serverId, int containerIndex);
    void refreshContainerDiagnostics(const QString &serverId, int containerIndex, int port);
    void fetchContainerSecret(const QString &serverId, int containerIndex);

    void clearCachedProfile(const QString &serverId, int containerIndex);

    QRegularExpression ipAddressRegExp();

    void mountSftpDrive(const QString &serverId, const QString &port, const QString &password, const QString &username);

    bool checkSshConnection();

    void setEncryptedPassphrase(QString passphrase);

    void addEmptyServer();

    void checkDomain(const QString &serverId, const QString &domain);

    void validateConfig();

    Q_INVOKABLE void updateProtocols(const QString &serverId, int containerIndex);

    void openServerSettings(const QString &serverId, int containerIndex, int protocolIndex);
    void openClientSettings(const QString &serverId, int containerIndex, int protocolIndex);

    int defaultPort(int protocolIndex);
    int getPortForInstall(int protocolIndex);
    int defaultTransportProto(int protocolIndex);
    bool defaultPortChangeable(int protocolIndex);
    bool defaultTransportProtoChangeable(int protocolIndex);

signals:
    void installContainerFinished(const QString &finishMessage, bool isServiceInstall);
    void installServerFinished(const QString &finishMessage);

    void updateContainerFinished(const QString &message, bool closePage);

    void scanServerFinished(bool isInstalledContainerFound);

    void rebootServerFinished(const QString &finishedMessage);
    void updateServerPackagesFinished(const QString &finishedMessage);
    void removeServerFinished(const QString &finishedMessage);
    void removeAllContainersFinished(const QString &finishedMessage);
    void removeContainerFinished(const QString &finishedMessage);
    void setContainerEnabledFinished(bool enabled);
    void containerStatusRefreshed(int status, int errorCode);
    void containerDiagnosticsRefreshed(bool portReachable, bool upstreamReachable, int clientsConnected,
                                       const QString &lastConfigRefresh, const QString &statsEndpoint);
    void containerSecretFetched(const QString &secret);

    void installationErrorOccurred(ErrorCode errorCode);
    void wrongInstallationUser(const QString &message);

    void xrayKeyMigrationNeedsConfirm(const QString &message);
    void xrayServerChecked(bool settingsDiffer, int peopleWithAccess);
    void xrayServerUnreadable();

    void serverAlreadyExists(int serverIndex);

    void passphraseRequestStarted();
    void passphraseRequestFinished();

    void serverIsBusy(const bool isBusy);
    void cancelInstallation();

    void cachedProfileCleared(const QString &message);
    void apiConfigRemoved(const QString &message);

    void configValidated(bool isValid);
    void domainChecked(const QString &domain, const QString &errorMessage);

private:

    InstallController* m_installController;
    ServersController* m_serversController;
    SettingsController* m_settingsController;
    ProtocolsModel* m_protocolModel;
    UsersController* m_usersController;

    AwgConfigModel* m_awgConfigModel;
    WireGuardConfigModel* m_wireGuardConfigModel;
    OpenVpnConfigModel* m_openVpnConfigModel;
    XraySettingsModel* m_xraySettingsModel;
    TorConfigModel* m_torConfigModel;
#ifdef Q_OS_WINDOWS
    Ikev2ConfigModel* m_ikev2ConfigModel;
#endif
    SftpConfigModel* m_sftpConfigModel;
    Socks5ProxyConfigModel* m_socks5ConfigModel;
    MtProxyConfigModel* m_mtProxyConfigModel;
    TelemtConfigModel* m_telemtConfigModel;
    TProxyConfigModel* m_tProxyConfigModel;
    ConnectionController* m_connectionController;

    ServerCredentials m_processedServerCredentials;

    QString m_privateKeyPassphrase;

    bool m_serverConfigUpdateInProgress = false;
    InstallController::XrayServerState m_xrayServerState;
    bool m_xrayServerUnreadable = false;

    void updateProtocolConfigModel(const QString &serverId, int containerIndex, int protocolIndex);

    bool buildContainerConfigFromModel(int containerIndex, int protocolIndex, ContainerConfig &containerConfig);
};

#endif // INSTALLUICONTROLLER_H
