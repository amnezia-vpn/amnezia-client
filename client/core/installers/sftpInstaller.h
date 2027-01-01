#ifndef SFTPINSTALLER_H
#define SFTPINSTALLER_H

#include "installerBase.h"

class SftpInstaller : public InstallerBase
{
    Q_OBJECT
public:
    explicit SftpInstaller(QObject *parent = nullptr);

    amnezia::ContainerConfig generateConfig(amnezia::DockerContainer container, int port, amnezia::TransportProto transportProto) override;
    amnezia::ErrorCode extractConfigFromContainer(amnezia::DockerContainer container, const amnezia::ServerCredentials &credentials,
                                         SshSession* serverController, amnezia::ContainerConfig &config) override;

    static amnezia::ErrorCode writeUsersConfig(SshSession &sshSession, const amnezia::ServerCredentials &credentials,
                                               const amnezia::ContainerConfig &config);
    static amnezia::ErrorCode applyUsersConfigPassword(SshSession &sshSession,
                                                       const amnezia::ServerCredentials &credentials);
};

#endif // SFTPINSTALLER_H

