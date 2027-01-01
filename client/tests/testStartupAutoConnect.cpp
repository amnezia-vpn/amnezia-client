#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtNetwork/private/qnetworkinformation_p.h>

#include "amneziaApplication.h"
#include "core/models/selfhosted/selfHostedUserServerConfig.h"
#include "utils/testCoreController.h"

using namespace amnezia;
using namespace std::chrono_literals;
using Reachability = QNetworkInformation::Reachability;
using ConnectionState = Vpn::ConnectionState;

static const auto testNetworkName = QStringLiteral("test-network");
static constexpr auto testNetworkFeatures = QNetworkInformation::Feature::Reachability;

class TestNetworkBackend : public QNetworkInformationBackend
{
public:
    using QNetworkInformationBackend::setReachability;

    QString name() const override
    {
        return testNetworkName;
    }
    QNetworkInformation::Features featuresSupported() const override
    {
        return testNetworkFeatures;
    }
};

class TestNetworkFactory : public QNetworkInformationBackendFactory
{
public:
    QString name() const override
    {
        return testNetworkName;
    }
    QNetworkInformation::Features featuresSupported() const override
    {
        return testNetworkFeatures;
    }

    QNetworkInformationBackend *create(QNetworkInformation::Features) const override
    {
        backend = new TestNetworkBackend;
        return backend;
    }

    mutable TestNetworkBackend *backend = nullptr;
};

class TestStartupAutoConnect : public QObject
{
    Q_OBJECT

private:
    TestNetworkFactory m_network;

private slots:
    void initTestCase()
    {
        QVERIFY(QNetworkInformation::loadBackendByName(m_network.name()));
        QVERIFY(m_network.backend);
    }

    void startupAutoConnect_data()
    {
        QTest::addColumn<bool>("networkRecovers");
        QTest::addColumn<ConnectionState>("vpnState");
        QTest::addColumn<bool>("autoConnectEnabled");
        QTest::newRow("connect once after network recovery") << true << ConnectionState::Disconnected << true;
        QTest::newRow("connect once after the deadline") << false << ConnectionState::Disconnected << true;
        QTest::newRow("keep an existing manual connection") << true << ConnectionState::Connected << true;
        QTest::newRow("keep a manual connection in progress at timeout") << false << ConnectionState::Connecting << true;
        QTest::newRow("disable auto-connect while waiting") << false << ConnectionState::Disconnected << false;
    }

    void startupAutoConnect()
    {
        QFETCH(bool, networkRecovers);
        QFETCH(ConnectionState, vpnState);
        QFETCH(bool, autoConnectEnabled);
        m_network.backend->setReachability(Reachability::Disconnected);

        SecureQSettings settings("AmneziaVPN-Test", QTest::currentDataTag(), nullptr, false);
        SecureAppSettingsRepository(&settings).setAutoConnect(true);
        SelfHostedUserServerConfig unsupportedProfile { };
        unsupportedProfile.hostName = QStringLiteral("vpn.example.test");
        unsupportedProfile.defaultContainer = DockerContainer::Cloak;
        SecureServersRepository servers(&settings);
        const auto id = servers.addServer("startup-test", unsupportedProfile.toJson(),
                                          serverConfigUtils::ConfigType::SelfHostedUser);
        QCOMPARE(servers.defaultServerId(), id);

        auto vpn = QSharedPointer<VpnConnection>::create(nullptr, nullptr);
        QElapsedTimer startup;
        startup.start();
        TestCoreController core(vpn, &settings, nullptr);
        auto *ui = core.m_connectionUiController;
        auto *controller = core.findChild<ConnectionController *>();
        QVERIFY(controller);
        QSignalSpy connectionErrorSpy(ui, &ConnectionUiController::connectionErrorOccurred);
        QSignalSpy disconnectSpy(controller, &ConnectionController::closeConnectionRequested);

        QVERIFY(!connectionErrorSpy.wait(networkRecovers ? 1500ms : 6s));
        QCOMPARE(connectionErrorSpy.count(), 0);
        m_network.backend->setReachability(Reachability::Unknown);
        QCOMPARE(connectionErrorSpy.count(), 0);
        controller->setConnectionState(vpnState);
        core.m_settingsUiController->toggleAutoConnect(autoConnectEnabled);
        const bool expectAttempt = autoConnectEnabled && vpnState == ConnectionState::Disconnected;
        if (networkRecovers) {
            m_network.backend->setReachability(Reachability::Online);
        } else {
            QCOMPARE(connectionErrorSpy.wait(8s), expectAttempt);
            QVERIFY(startup.durationElapsed() >= 10500ms);
        }
        QCOMPARE(connectionErrorSpy.count(), expectAttempt ? 1 : 0);
        if (expectAttempt) {
            const auto error = connectionErrorSpy.first().first().value<ErrorCode>();
            QVERIFY(error == ErrorCode::AmneziaServiceNotRunning || error == ErrorCode::LegacyContainerNotSupportedError);
        }
        m_network.backend->setReachability(Reachability::Disconnected);
        m_network.backend->setReachability(Reachability::Online);
        if (networkRecovers && expectAttempt)
            QVERIFY(!connectionErrorSpy.wait(11s));
        QCOMPARE(connectionErrorSpy.count(), expectAttempt ? 1 : 0);
        QCOMPARE(disconnectSpy.count(), 0);
        QCOMPARE(ui->isConnected(), vpnState == ConnectionState::Connected);
        QCOMPARE(ui->isConnectionInProgress(), vpnState == ConnectionState::Connecting);
    }
};

int main(int argc, char *argv[])
{
    QTemporaryDir config;
    if (!config.isValid())
        return 1;
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    AmneziaApplication app(argc, argv);
    TestStartupAutoConnect test;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&test, argc, argv);
}

#include "testStartupAutoConnect.moc"
