#include "sftpInstaller.h"

#include "core/utils/containerEnum.h"
#include "core/utils/containers/containerUtils.h"
#include "core/utils/protocolEnum.h"
#include "core/utils/protocolEnum.h"
#include "core/protocols/protocolUtils.h"
#include "core/utils/constants/configKeys.h"
#include "core/utils/constants/protocolConstants.h"
#include "core/utils/selfhosted/scriptsRegistry.h"
#include "core/utils/selfhosted/sshSession.h"
#include "core/utils/utilities.h"
#include "core/models/protocols/sftpProtocolConfig.h"

using namespace amnezia;
using namespace ProtocolUtils;

SftpInstaller::SftpInstaller(QObject *parent)
    : InstallerBase(parent)
{
}

ContainerConfig SftpInstaller::generateConfig(DockerContainer container, int port, TransportProto transportProto)
{
    ContainerConfig config = createBaseConfig(container, port, transportProto);
    
    if (auto* sftpConfig = config.getSftpProtocolConfig()) {
        sftpConfig->userName = protocols::sftp::defaultUserName;
        sftpConfig->password = Utils::getRandomString(16);
    }
    
    return config;
}

ErrorCode SftpInstaller::extractConfigFromContainer(DockerContainer, const ServerCredentials &, SshSession *,
                                                    ContainerConfig &config)
{
    if (auto *sftpConfig = config.getSftpProtocolConfig()) {
        sftpConfig->userName = protocols::sftp::defaultUserName;
    }

    return ErrorCode::NoError;
}

ErrorCode SftpInstaller::writeUsersConfig(SshSession &sshSession, const ServerCredentials &credentials,
                                          const ContainerConfig &config)
{
    const auto *sftpConfig = config.getSftpProtocolConfig();
    if (!sftpConfig) {
        return ErrorCode::InternalError;
    }

    const QString passwordFile = QString("/tmp/%1.tmp").arg(Utils::getRandomString(16));
    ErrorCode errorCode = sshSession.uploadFileToHost(
            credentials, QString("%1:%2\n").arg(sftpConfig->userName, sftpConfig->password).toUtf8(), passwordFile);
    if (errorCode != ErrorCode::NoError) {
        return errorCode;
    }

    QString stdOut;
    auto cbReadStd = [&](const QString &data, libssh::Client &) {
        stdOut += data + "\n";
        return ErrorCode::NoError;
    };

    const QString script =
            QString("sudo cat %1 | sudo docker run --rm -i --log-driver none --network none --entrypoint bash "
                    "-v $DOCKERFILE_FOLDER:/out $CONTAINER_NAME -c '"
                    "useradd \"$0\" && chpasswd && umask 077 && "
                    "printf \"%s:%s:e:::upload\\n\" \"$0\" \"$(getent shadow \"$0\" | cut -d: -f2)\" "
                    "> /out/users.conf && echo amnezia_sftp_users_conf=ok' %2")
                    .arg(passwordFile, sftpConfig->userName);
    const ScriptVars vars = genBaseVars(credentials, DockerContainer::Sftp, QString(), QString());
    errorCode = sshSession.runScript(credentials, SshSession::replaceVars(script, vars), cbReadStd, cbReadStd);
    sshSession.runScript(credentials, QString("sudo shred -u %1").arg(passwordFile));

    if (errorCode != ErrorCode::NoError) {
        return errorCode;
    }
    if (!stdOut.contains(QLatin1String("amnezia_sftp_users_conf=ok"))) {
        return ErrorCode::ServerDockerFailedError;
    }

    return ErrorCode::NoError;
}

ErrorCode SftpInstaller::applyUsersConfigPassword(SshSession &sshSession, const ServerCredentials &credentials)
{
    QString stdOut;
    auto cbReadStd = [&](const QString &data, libssh::Client &) {
        stdOut += data + "\n";
        return ErrorCode::NoError;
    };

    const QString script = QStringLiteral("sudo cut -d: -f1,2 $DOCKERFILE_FOLDER/users.conf | "
                                          "sudo docker exec -i $CONTAINER_NAME chpasswd -e && "
                                          "echo amnezia_sftp_password_applied=ok");
    const ScriptVars vars = genBaseVars(credentials, DockerContainer::Sftp, QString(), QString());
    ErrorCode errorCode = sshSession.runScript(credentials, SshSession::replaceVars(script, vars), cbReadStd, cbReadStd);

    if (errorCode != ErrorCode::NoError) {
        return errorCode;
    }
    if (!stdOut.contains(QLatin1String("amnezia_sftp_password_applied=ok"))) {
        return ErrorCode::ServerDockerFailedError;
    }

    return ErrorCode::NoError;
}
