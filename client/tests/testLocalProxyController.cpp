#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSignalSpy>
#include <QTest>
#include <QUuid>

#include "core/controllers/localProxyController.h"
#include "core/repositories/secureAppSettingsRepository.h"
#include "core/repositories/secureServersRepository.h"
#include "core/utils/constants/apiKeys.h"
#include "core/utils/constants/configKeys.h"
#include "core/utils/containers/containerUtils.h"
#include "core/utils/localProxy/localProxyConstants.h"
#include "core/utils/serverConfigUtils.h"
#include "secureQSettings.h"

using namespace amnezia;

namespace
{
    class FakeLocalProxyController : public LocalProxyController
    {
    public:
        using LocalProxyController::LocalProxyController;

        QSet<quint16> unavailableApiPorts;
        quint16 startedApiPort = 0;
        bool xrayStartResult = true;
        bool xrayStopResult = true;
        bool xrayRunning = false;
        int startCount = 0;
        int stopCount = 0;
        QSet<int> busyPorts;

    protected:
        bool startApi(quint16 port) override
        {
            if (unavailableApiPorts.contains(port)) {
                return false;
            }
            startedApiPort = port;
            return true;
        }

        void stopApi() override
        {
        }

        bool startXrayEngine(const QString &) override
        {
            if (!xrayStartResult) {
                return false;
            }
            ++startCount;
            xrayRunning = true;
            return true;
        }

        bool stopXrayEngine() override
        {
            if (!xrayRunning) {
                return true;
            }
            if (!xrayStopResult) {
                return false;
            }
            ++stopCount;
            xrayRunning = false;
            return true;
        }

        bool isXrayEngineRunning() const override
        {
            return xrayRunning;
        }

        bool isPortAvailable(int port) const override
        {
            return !busyPorts.contains(port);
        }
    };

    QJsonObject buildPremiumServerJson(const QString &name, const QJsonObject &xrayConfig)
    {
        QJsonObject xrayProto;
        xrayProto.insert(configKey::lastConfig,
                         QString::fromUtf8(QJsonDocument(xrayConfig).toJson(QJsonDocument::Compact)));

        QJsonObject xrayContainer;
        xrayContainer.insert(configKey::container, ContainerUtils::containerToString(DockerContainer::Xray));
        xrayContainer.insert(QString(configKey::xray), xrayProto);

        QJsonObject apiConfig;
        apiConfig.insert(apiDefs::key::serviceType, QStringLiteral("amnezia-premium"));

        QJsonObject server;
        server.insert(configKey::name, name);
        server.insert(configKey::description, name);
        server.insert(configKey::configVersion, static_cast<int>(serverConfigUtils::ConfigSource::AmneziaGateway));
        server.insert(configKey::defaultContainer, ContainerUtils::containerToString(DockerContainer::Xray));
        server.insert(apiDefs::key::apiConfig, apiConfig);
        server.insert(configKey::containers, QJsonArray { xrayContainer });
        return server;
    }

    QJsonObject buildSampleXrayConfig(const QString &listenAddr, const QString &fingerprint)
    {
        QJsonObject inbound;
        inbound.insert(QStringLiteral("listen"), listenAddr);
        inbound.insert(QStringLiteral("port"), 10808);
        inbound.insert(QStringLiteral("protocol"), QStringLiteral("socks"));

        QJsonObject realitySettings;
        realitySettings.insert(QStringLiteral("fingerprint"), fingerprint);

        QJsonObject streamSettings;
        streamSettings.insert(QStringLiteral("realitySettings"), realitySettings);

        QJsonObject outbound;
        outbound.insert(QStringLiteral("protocol"), QStringLiteral("vless"));
        outbound.insert(QStringLiteral("streamSettings"), streamSettings);

        QJsonObject root;
        root.insert(QStringLiteral("inbounds"), QJsonArray { inbound });
        root.insert(QStringLiteral("outbounds"), QJsonArray { outbound });
        return root;
    }
}

class TestLocalProxyController : public QObject
{
    Q_OBJECT

private:
    SecureQSettings *m_settings = nullptr;
    SecureServersRepository *m_serversRepository = nullptr;
    SecureAppSettingsRepository *m_appSettingsRepository = nullptr;

private slots:
    void initTestCase()
    {
        const QString testOrg = QStringLiteral("AmneziaVPN-LocalProxyTest-") + QUuid::createUuid().toString();
        m_settings = new SecureQSettings(testOrg, QStringLiteral("amnezia-client"), nullptr, false);
        m_serversRepository = new SecureServersRepository(m_settings, this);
        m_appSettingsRepository = new SecureAppSettingsRepository(m_settings, this);
    }

    void cleanupTestCase()
    {
        m_settings->clearSettings();
        delete m_appSettingsRepository;
        delete m_serversRepository;
        delete m_settings;
    }

    void init()
    {
        m_settings->clearSettings();
        m_serversRepository->invalidateCache();
    }

    void startsProxyWhenControlApiPortUnavailable()
    {
        const QString serverId = m_serversRepository->addServer(
                QStringLiteral("prem-1"),
                buildPremiumServerJson(QStringLiteral("Amnezia Premium"),
                                       buildSampleXrayConfig(QStringLiteral("127.0.0.1"), QStringLiteral("chrome"))),
                serverConfigUtils::ConfigType::AmneziaPremiumV2);

        FakeLocalProxyController controller(m_serversRepository, m_appSettingsRepository, nullptr);
        controller.unavailableApiPorts = { localProxy::apiPort, localProxy::fallbackApiPort };

        QSignalSpy failedSpy(&controller, &LocalProxyController::startFailed);

        QVERIFY(controller.enable(serverId, 10810));
        QVERIFY(controller.isEnabled());
        QCOMPARE(controller.activePort(), 10810);
        QVERIFY(!controller.isApiRunning());
        QCOMPARE(failedSpy.count(), 0);
    }

    void startsControlApiOnFallbackPortWhenPrimaryUnavailable()
    {
        const QString serverId = m_serversRepository->addServer(
                QStringLiteral("prem-fallback"),
                buildPremiumServerJson(QStringLiteral("Amnezia Premium"),
                                       buildSampleXrayConfig(QStringLiteral("127.0.0.1"), QStringLiteral("chrome"))),
                serverConfigUtils::ConfigType::AmneziaPremiumV2);

        FakeLocalProxyController controller(m_serversRepository, m_appSettingsRepository, nullptr);
        controller.unavailableApiPorts = { localProxy::apiPort };

        QVERIFY(controller.enable(serverId, 10810));
        QVERIFY(controller.isApiRunning());
        QCOMPARE(controller.startedApiPort, localProxy::fallbackApiPort);
    }

    void restartsXrayOnServerEditedEvenWithoutControlApi()
    {
        const QString serverId = m_serversRepository->addServer(
                QStringLiteral("prem-edit"),
                buildPremiumServerJson(QStringLiteral("Amnezia Premium"),
                                       buildSampleXrayConfig(QStringLiteral("127.0.0.1"), QStringLiteral("chrome"))),
                serverConfigUtils::ConfigType::AmneziaPremiumV2);

        FakeLocalProxyController controller(m_serversRepository, m_appSettingsRepository, nullptr);
        controller.unavailableApiPorts = { localProxy::apiPort, localProxy::fallbackApiPort };

        QVERIFY(controller.enable(serverId, 10810));
        QCOMPARE(controller.startCount, 1);
        QCOMPARE(controller.stopCount, 0);

        controller.onServerEdited(serverId);
        QVERIFY(controller.isEnabled());
        QCOMPARE(controller.startCount, 2);
        QCOMPARE(controller.stopCount, 1);
    }
};

QTEST_MAIN(TestLocalProxyController)
#include "testLocalProxyController.moc"
