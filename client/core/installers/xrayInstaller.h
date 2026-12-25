#ifndef XRAYINSTALLER_H
#define XRAYINSTALLER_H

#include <QJsonArray>

#include "core/models/protocols/xrayProtocolConfig.h"
#include "installerBase.h"

class XrayInstaller : public InstallerBase
{
    Q_OBJECT
public:
    explicit XrayInstaller(QObject *parent = nullptr);

    static amnezia::ErrorCode readServerConfig(amnezia::DockerContainer container,
                                               const amnezia::ServerCredentials &credentials, SshSession *sshSession,
                                               amnezia::XrayServerConfig &serverConfig, QJsonArray &clients);

    amnezia::ErrorCode extractConfigFromContainer(amnezia::DockerContainer container, const amnezia::ServerCredentials &credentials,
                                         SshSession* serverController, amnezia::ContainerConfig &config) override;
};

#endif // XRAYINSTALLER_H

