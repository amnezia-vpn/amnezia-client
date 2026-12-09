#include <QSignalSpy>
#include <QTest>
#include <QUuid>

#include "core/models/selfhosted/selfHostedAdminServerConfig.h"
#include "core/utils/constants/configKeys.h"
#include "secureQSettings.h"
#include "utils/testCoreController.h"
#include "vpnConnection.h"

using namespace amnezia;

namespace
{
    const QString trustedHostKey = QStringLiteral("ssh-ed25519 SHA256:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
    const QString hostName = QStringLiteral("host.test");
    constexpr int port = 2222;
}

class TestSshHostKeyStorage : public QObject
{
    Q_OBJECT

private:
    TestCoreController *m_coreController = nullptr;
    SecureQSettings *m_settings = nullptr;

    ServerCredentials credentials(const QString &host, int serverPort) const
    {
        ServerCredentials credentials;
        credentials.hostName = host;
        credentials.port = serverPort;
        credentials.userName = QStringLiteral("root");
        credentials.secretData = QStringLiteral("password");
        return credentials;
    }

    QString lastServerHostKey() const
    {
        const QString serverId = m_coreController->m_serversRepository->orderedServerIds().last();
        return m_coreController->m_serversRepository->selfHostedAdminConfig(serverId)->sshHostKey;
    }

private slots:
    void initTestCase()
    {
        m_settings = new SecureQSettings("AmneziaVPN-Test-" + QUuid::createUuid().toString(), "amnezia-client", nullptr, false);
        auto vpnConnection = QSharedPointer<VpnConnection>::create(nullptr, nullptr);
        m_coreController = new TestCoreController(vpnConnection, m_settings, nullptr, this);
    }

    void cleanupTestCase()
    {
        m_settings->clearSettings();
        delete m_coreController;
        delete m_settings;
    }

    void init()
    {
        m_settings->clearSettings();
        m_coreController->m_serversRepository->invalidateCache();
        m_coreController->m_installUiController->clearProcessedServerCredentials();
    }

    void adminConfigStoresHostKey()
    {
        SelfHostedAdminServerConfig config;
        config.hostName = hostName;
        config.port = port;
        config.userName = QStringLiteral("root");
        config.password = QStringLiteral("password");
        config.sshHostKey = trustedHostKey;

        const QJsonObject json = config.toJson();
        QCOMPARE(json.value(configKey::sshHostKey).toString(), trustedHostKey);

        const SelfHostedAdminServerConfig restored = SelfHostedAdminServerConfig::fromJson(json);
        QCOMPARE(restored.sshHostKey, trustedHostKey);
        QCOMPARE(restored.credentials().hostKey, trustedHostKey);

        config.sshHostKey.clear();
        QVERIFY(!config.toJson().contains(configKey::sshHostKey));
    }

    void trustedHostKeyIsSharedByServersWithSameHostAndPort()
    {
        InstallController *installController = m_coreController->m_installController;
        installController->addEmptyServer(credentials(hostName, port));
        installController->addEmptyServer(credentials(hostName, port));
        installController->addEmptyServer(credentials(hostName, 22));
        installController->addEmptyServer(credentials(QStringLiteral("other.test"), port));

        QCOMPARE(installController->trustedSshHostKey(hostName, port), QString());
        installController->trustSshHostKey(hostName, port, trustedHostKey);
        QCOMPARE(installController->trustedSshHostKey(hostName, port), trustedHostKey);

        const QVector<QString> serverIds = m_coreController->m_serversRepository->orderedServerIds();
        QCOMPARE(serverIds.size(), 4);
        QCOMPARE(m_coreController->m_serversRepository->selfHostedAdminConfig(serverIds.at(0))->credentials().hostKey, trustedHostKey);
        QCOMPARE(m_coreController->m_serversRepository->selfHostedAdminConfig(serverIds.at(1))->credentials().hostKey, trustedHostKey);
        QCOMPARE(m_coreController->m_serversRepository->selfHostedAdminConfig(serverIds.at(2))->credentials().hostKey, QString());
        QCOMPARE(m_coreController->m_serversRepository->selfHostedAdminConfig(serverIds.at(3))->credentials().hostKey, QString());
    }

    void newServerKeepsHostKeyTrustedInWizard()
    {
        InstallUiController *installUiController = m_coreController->m_installUiController;
        installUiController->setProcessedServerCredentials(QString("%1:%2").arg(hostName).arg(port), "root", "password");
        installUiController->trustSshHostKey(hostName, port, trustedHostKey);
        installUiController->setProcessedServerCredentials(QString("%1:%2").arg(hostName).arg(port), "root", "new-password");

        installUiController->addEmptyServer();

        QCOMPARE(lastServerHostKey(), trustedHostKey);
    }

    void newServerDropsHostKeyWhenHostChangesInWizard()
    {
        InstallUiController *installUiController = m_coreController->m_installUiController;
        installUiController->setProcessedServerCredentials(QString("%1:%2").arg(hostName).arg(port), "root", "password");
        installUiController->trustSshHostKey(hostName, port, trustedHostKey);
        installUiController->setProcessedServerCredentials(QString("other.test:%1").arg(port), "root", "password");
        installUiController->setProcessedServerCredentials(QString("%1:%2").arg(hostName).arg(port), "root", "password");

        installUiController->addEmptyServer();

        QCOMPARE(lastServerHostKey(), QString());
    }

    void hostKeyErrorsPointToServerManagement_data()
    {
        QTest::addColumn<ErrorCode>("errorCode");

        QTest::newRow("changed key") << ErrorCode::SshHostKeyMismatchError;
        QTest::newRow("unknown key") << ErrorCode::SshHostKeyUnknownError;
    }

    void hostKeyErrorsPointToServerManagement()
    {
        QFETCH(ErrorCode, errorCode);

        PageController *pageController = m_coreController->pageController();
        QSignalSpy drawerSpy(pageController, &PageController::showSshHostKeyDrawer);
        QSignalSpy errorMessageSpy(pageController, qOverload<const QString &>(&PageController::showErrorMessage));

        emit pageController->showErrorMessage(errorCode);

        QCOMPARE(drawerSpy.count(), 0);
        QCOMPARE(errorMessageSpy.count(), 1);
        QVERIFY(errorMessageSpy.at(0).at(0).toString().contains("server Management"));
    }

    void containerStatusHostKeyErrorShowsAMessage()
    {
        PageController *pageController = m_coreController->pageController();
        QSignalSpy drawerSpy(pageController, &PageController::showSshHostKeyDrawer);
        QSignalSpy errorMessageSpy(pageController, qOverload<const QString &>(&PageController::showErrorMessage));

        emit m_coreController->m_installUiController->sshHostKeyRejected(ErrorCode::SshHostKeyUnknownError);

        QCOMPARE(drawerSpy.count(), 0);
        QCOMPARE(errorMessageSpy.count(), 1);
    }

    void hostKeyConfirmationRequestOpensTheDrawer()
    {
        QSignalSpy drawerSpy(m_coreController->pageController(), &PageController::showSshHostKeyDrawer);

        emit m_coreController->m_installUiController->sshHostKeyConfirmationRequested();

        QCOMPARE(drawerSpy.count(), 1);
    }

    void trustedSshHostKeyOfServer()
    {
        InstallUiController *installUiController = m_coreController->m_installUiController;
        m_coreController->m_installController->addEmptyServer(credentials(hostName, port));
        const QString serverId = m_coreController->m_serversRepository->orderedServerIds().last();

        QCOMPARE(installUiController->trustedSshHostKey(serverId), QString());
        installUiController->trustSshHostKey(hostName, port, trustedHostKey);
        QCOMPARE(installUiController->trustedSshHostKey(serverId), trustedHostKey);
        QCOMPARE(installUiController->trustedSshHostKey(QStringLiteral("missing-server")), QString());
    }

    void trustingHostKeyIsAnnounced()
    {
        InstallUiController *installUiController = m_coreController->m_installUiController;
        QSignalSpy trustedSpy(installUiController, &InstallUiController::sshHostKeyTrusted);

        installUiController->trustSshHostKey(hostName, port, trustedHostKey);

        QCOMPARE(trustedSpy.count(), 1);
    }
};

QTEST_MAIN(TestSshHostKeyStorage)
#include "testSshHostKeyStorage.moc"
