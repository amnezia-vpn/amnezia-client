#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSignalSpy>
#include <QTest>
#include <QUuid>

#include <algorithm>
#include <functional>
#include <libssh/libssh.h>

#include "core/controllers/selfhosted/installController.h"
#include "core/installers/sftpInstaller.h"
#include "core/models/containerConfig.h"
#include "core/models/protocols/sftpProtocolConfig.h"
#include "core/protocols/protocolUtils.h"
#include "core/utils/commonStructs.h"
#include "core/utils/containerEnum.h"
#include "core/utils/errorCodes.h"
#include "core/utils/protocolEnum.h"
#include "core/utils/selfhosted/sshSession.h"
#include "secureQSettings.h"
#include "utils/testCoreController.h"
#include "utils/testUtils.h"
#include "vpnConnection.h"

using namespace amnezia;
using namespace amnezia::test;

class TestSftpHostKey : public QObject
{
    Q_OBJECT

private:
    static constexpr int mountTimeoutMs = 60000;

    ServerCredentials m_credentials;
    SecureQSettings *m_settings = nullptr;
    TestCoreController *m_coreController = nullptr;
    QString m_serverId;
    QString m_containerHostPublicKey;
    QString m_sftpPassword;
    QString m_mountPath;

    InstallController *installController() const
    {
        return m_coreController->m_installController;
    }

    Q_INVOKABLE void ignoreFolderOpening(const QUrl &) const
    {
    }

    SftpProtocolConfig storedSftpConfig() const
    {
        const auto adminConfig = m_coreController->m_serversRepository->selfHostedAdminConfig(m_serverId);
        return *adminConfig->containers.value(DockerContainer::Sftp).getSftpProtocolConfig();
    }

    void editStoredSftpConfig(const std::function<void(SftpProtocolConfig &)> &edit)
    {
        auto adminConfig = m_coreController->m_serversRepository->selfHostedAdminConfig(m_serverId);
        edit(*adminConfig->containers[DockerContainer::Sftp].getSftpProtocolConfig());
        m_coreController->m_serversRepository->editServer(m_serverId, adminConfig->toJson(),
                                                          serverConfigUtils::ConfigType::SelfHostedAdmin);
    }

    void storeSftpCredentials(const QString &hostPublicKey, const QString &password)
    {
        editStoredSftpConfig([&](SftpProtocolConfig &config) {
            config.hostPublicKey = hostPublicKey;
            config.password = password;
        });
    }

    static QString generatedHostPublicKey()
    {
        ssh_key key = nullptr;
        char *base64 = nullptr;
        QString hostPublicKey;
        if (ssh_pki_generate(SSH_KEYTYPE_ED25519, 0, &key) == SSH_OK
            && ssh_pki_export_pubkey_base64(key, &base64) == SSH_OK) {
            hostPublicKey = QStringLiteral("ssh-ed25519 ") + QString::fromLatin1(base64);
        }
        ssh_string_free_char(base64);
        ssh_key_free(key);
        return hostPublicKey;
    }

    static QString runAndRead(const QString &program, const QStringList &arguments)
    {
        QProcess process;
        process.start(program, arguments);
        process.waitForFinished();
        return QString::fromUtf8(process.readAllStandardOutput());
    }

    bool isMounted() const
    {
#ifdef Q_OS_WINDOWS
        return !m_mountPath.isEmpty() && QFileInfo::exists(m_mountPath + QStringLiteral("/"));
#else
        return runAndRead(QStringLiteral("mount"), {}).contains(QStringLiteral(" on %1 ").arg(m_mountPath));
#endif
    }

    void unmount() const
    {
#if defined(Q_OS_WINDOWS)
        for (QProcess *process : installController()->findChildren<QProcess *>(Qt::FindDirectChildrenOnly)) {
            if (process->state() != QProcess::NotRunning) {
                process->kill();
            }
        }
#elif defined(Q_OS_MACOS)
        QProcess::execute(QStringLiteral("umount"), { m_mountPath });
#else
        if (QProcess::execute(QStringLiteral("fusermount3"), { QStringLiteral("-u"), m_mountPath }) != 0) {
            QProcess::execute(QStringLiteral("fusermount"), { QStringLiteral("-u"), m_mountPath });
        }
#endif
    }

    bool sshfsProcessesFinished() const
    {
        const QList<QProcess *> processes = installController()->findChildren<QProcess *>();
        return std::all_of(processes.cbegin(), processes.cend(),
                           [](const QProcess *process) { return process->state() == QProcess::NotRunning; });
    }

    void startMount()
    {
        const ErrorCode errorCode = installController()->mountSftpDrive(m_serverId);
        if (errorCode == ErrorCode::SshfsExecutableMissing) {
            QSKIP("sshfs is not installed");
        }
        QCOMPARE(errorCode, ErrorCode::NoError);
#ifdef Q_OS_WINDOWS
        const QList<QProcess *> processes = installController()->findChildren<QProcess *>(Qt::FindDirectChildrenOnly);
        QVERIFY(!processes.isEmpty());
        m_mountPath = processes.last()->arguments().value(1);
#endif
    }

    static ErrorCode firstFailure(const QSignalSpy &failures)
    {
        return failures.isEmpty() ? ErrorCode::NoError : failures.first().first().value<ErrorCode>();
    }

    void expectMountedThenUnmount(const QSignalSpy &failures)
    {
        QTRY_VERIFY_WITH_TIMEOUT(isMounted() || failures.count() > 0, mountTimeoutMs);
        QCOMPARE(firstFailure(failures), ErrorCode::NoError);
        unmount();
        QTRY_VERIFY_WITH_TIMEOUT(!isMounted() && sshfsProcessesFinished(), mountTimeoutMs);
        QCOMPARE(firstFailure(failures), ErrorCode::NoError);
    }

    ErrorCode waitForMountFailure(const QSignalSpy &failures)
    {
        if (!QTest::qWaitFor([&]() { return failures.count() > 0 || isMounted(); }, mountTimeoutMs)) {
            return ErrorCode::NoError;
        }
        return firstFailure(failures);
    }

private slots:
    void initTestCase()
    {
        m_credentials.hostName = getEnvValue("SELF_HOSTED_SERVER_HOST_NAME");
        m_credentials.userName = getEnvValue("SELF_HOSTED_SERVER_USER_NAME");
        m_credentials.secretData = getEnvValue("SELF_HOSTED_SERVER_PASSWORD");
        m_credentials.port = getEnvValue("SELF_HOSTED_SERVER_SSH_PORT").toInt();
        if (m_credentials.port <= 0) {
            m_credentials.port = 22;
        }

        logEnvValueState("SELF_HOSTED_SERVER_HOST_NAME");
        logEnvValueState("SELF_HOSTED_SERVER_USER_NAME");
        logEnvValueState("SELF_HOSTED_SERVER_PASSWORD");
        logEnvValueState("SELF_HOSTED_SERVER_SSH_PORT");

        if (m_credentials.hostName.isEmpty() || m_credentials.userName.isEmpty() || m_credentials.secretData.isEmpty()) {
            QSKIP("Set SELF_HOSTED_SERVER_HOST_NAME, SELF_HOSTED_SERVER_USER_NAME, SELF_HOSTED_SERVER_PASSWORD");
        }

        qRegisterMetaType<ErrorCode>();
        ssh_init();
        trustServerHostKey(m_credentials);

        const QString testOrg = "AmneziaVPN-Test-" + QUuid::createUuid().toString();
        m_settings = new SecureQSettings(testOrg, "amnezia-client", nullptr, false);
        auto vpnConnection = QSharedPointer<VpnConnection>::create(nullptr, nullptr);
        m_coreController = new TestCoreController(vpnConnection, m_settings, nullptr, this);

        bool wasInstalled = false;
        const ErrorCode installError = installController()->installServer(m_credentials, DockerContainer::Sftp,
                                                                          ProtocolUtils::defaultPort(Proto::Sftp),
                                                                          TransportProto::Tcp, wasInstalled);
        QVERIFY2(installError == ErrorCode::NoError,
                 qPrintable(QStringLiteral("installServer(Sftp) failed, error %1").arg(static_cast<int>(installError))));
        m_serverId = m_coreController->m_serversRepository->serverIdAt(
                m_coreController->m_serversRepository->serversCount() - 1);
        qInfo().noquote() << "SFTP on the VPS:" << (wasInstalled ? "installed by this run" : "already there, reused");

        SshSession sshSession;
        QCOMPARE(SftpInstaller::readHostPublicKey(DockerContainer::Sftp, m_credentials, &sshSession,
                                                  m_containerHostPublicKey),
                 ErrorCode::NoError);
        QVERIFY(!m_containerHostPublicKey.isEmpty());

        const QString mountPort = getEnvValue("SFTP_E2E_MOUNT_PORT");
        logEnvValueState("SFTP_E2E_MOUNT_PORT");
        if (!mountPort.isEmpty()) {
            editStoredSftpConfig([&](SftpProtocolConfig &config) { config.port = mountPort; });
        }

        const SftpProtocolConfig sftpConfig = storedSftpConfig();
        m_sftpPassword = sftpConfig.password;
        QVERIFY(!m_sftpPassword.isEmpty());
#ifndef Q_OS_WINDOWS
        m_mountPath = QStringLiteral("%1/sftp:%2:%3").arg(QDir::homePath(), m_credentials.hostName, sftpConfig.port);
#endif

        QDesktopServices::setUrlHandler(QStringLiteral("file"), this, "ignoreFolderOpening");
    }

    void cleanupTestCase()
    {
        QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
        if (!m_coreController) {
            return;
        }
        if (!m_mountPath.isEmpty() && isMounted()) {
            unmount();
            QTest::qWaitFor([this]() { return !isMounted() && sshfsProcessesFinished(); }, mountTimeoutMs);
        }
#ifndef Q_OS_WINDOWS
        if (!m_mountPath.isEmpty()) {
            QDir().rmdir(m_mountPath);
        }
#endif
        ssh_finalize();
        m_settings->clearSettings();
        delete m_coreController;
        delete m_settings;
    }

    void storedHostPublicKeyMatchesContainer()
    {
        QCOMPARE(storedSftpConfig().hostPublicKey, m_containerHostPublicKey);
    }

    void scanRestoresChangedHostPublicKey()
    {
        const QString changedHostPublicKey = generatedHostPublicKey();
        QVERIFY(!changedHostPublicKey.isEmpty());
        storeSftpCredentials(changedHostPublicKey, m_sftpPassword);
        QCOMPARE(storedSftpConfig().hostPublicKey, changedHostPublicKey);

        QCOMPARE(installController()->scanServerForInstalledContainers(m_serverId), ErrorCode::NoError);

        QCOMPARE(storedSftpConfig().hostPublicKey, m_containerHostPublicKey);
    }

    void trustedHostKeyMounts()
    {
        storeSftpCredentials(m_containerHostPublicKey, m_sftpPassword);
        QSignalSpy failures(installController(), &InstallController::sftpMountFailed);

        startMount();
        if (QTest::currentTestResolved()) {
            return;
        }

        expectMountedThenUnmount(failures);
    }

    void invalidStoredHostPublicKeyIsRefetched_data()
    {
        QTest::addColumn<QString>("storedHostPublicKey");

        const QString otherHostPublicKey = generatedHostPublicKey();
        QTest::newRow("empty") << QString();
        QTest::newRow("extra known_hosts line") << m_containerHostPublicKey + "\n@cert-authority * " + otherHostPublicKey;
        QTest::newRow("comment") << m_containerHostPublicKey + " root@sftp";
        QTest::newRow("leading space") << " " + m_containerHostPublicKey;
        QTest::newRow("rsa key") << QStringLiteral("ssh-rsa AAAAB3NzaC1yc2EAAAADAQABAAABAQ==");
    }

    void invalidStoredHostPublicKeyIsRefetched()
    {
        QFETCH(QString, storedHostPublicKey);
        storeSftpCredentials(storedHostPublicKey, m_sftpPassword);
        QSignalSpy failures(installController(), &InstallController::sftpMountFailed);

        startMount();
        if (QTest::currentTestResolved()) {
            return;
        }

        QCOMPARE(storedSftpConfig().hostPublicKey, m_containerHostPublicKey);
        expectMountedThenUnmount(failures);
    }

    void changedHostKeyIsRejectedBeforeAuthentication_data()
    {
        QTest::addColumn<QString>("password");

        QTest::newRow("password") << m_sftpPassword;
        QTest::newRow("wrong password") << m_sftpPassword + "-wrong";
    }

    void changedHostKeyIsRejectedBeforeAuthentication()
    {
        QFETCH(QString, password);
        const QString changedHostPublicKey = generatedHostPublicKey();
        QCOMPARE(SftpInstaller::parseHostPublicKey(changedHostPublicKey), changedHostPublicKey);
        storeSftpCredentials(changedHostPublicKey, password);
        QSignalSpy failures(installController(), &InstallController::sftpMountFailed);

        startMount();
        if (QTest::currentTestResolved()) {
            return;
        }

        QCOMPARE(waitForMountFailure(failures), ErrorCode::SftpHostKeyMismatchError);
        QVERIFY(!isMounted());
        QTRY_VERIFY_WITH_TIMEOUT(sshfsProcessesFinished(), mountTimeoutMs);
        QCOMPARE(failures.count(), 1);
        QCOMPARE(storedSftpConfig().hostPublicKey, changedHostPublicKey);
    }

    void wrongPasswordReachesAuthenticationWithTrustedHostKey()
    {
        storeSftpCredentials(m_containerHostPublicKey, m_sftpPassword + "-wrong");
        QSignalSpy failures(installController(), &InstallController::sftpMountFailed);

        startMount();
        if (QTest::currentTestResolved()) {
            return;
        }

        QCOMPARE(waitForMountFailure(failures), ErrorCode::SftpMountError);
        QVERIFY(!isMounted());
        QTRY_VERIFY_WITH_TIMEOUT(sshfsProcessesFinished(), mountTimeoutMs);
    }
};

QTEST_MAIN(TestSftpHostKey)
#include "testSftpHostKey.moc"
