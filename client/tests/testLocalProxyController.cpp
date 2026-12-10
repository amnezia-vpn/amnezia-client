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
#include "core/utils/constants/protocolConstants.h"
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

        bool apiStartResult = true;
        bool xrayStartResult = true;
        bool xrayStopResult = true;
        bool xrayRunning = false;
        int startCount = 0;
        int stopCount = 0;
        QString lastStartedConfig;
        QSet<int> busyPorts;

    protected:
        bool startApi(quint16) override
        {
            return apiStartResult;
        }

        void stopApi() override
        {
        }

        bool startXrayEngine(const QString &config) override
        {
            if (!xrayStartResult) {
                return false;
            }
            ++startCount;
            xrayRunning = true;
            lastStartedConfig = config;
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
        controller.apiStartResult = false;

        QSignalSpy failedSpy(&controller, &LocalProxyController::startFailed);

        QVERIFY(controller.enable(serverId, 10810));
        QVERIFY(controller.isEnabled());
        QCOMPARE(controller.activePort(), 10810);
        QVERIFY(!controller.isApiRunning());
        QCOMPARE(failedSpy.count(), 0);
    }

    void restartsXrayOnServerEditedEvenWithoutControlApi()
    {
        const QString serverId = m_serversRepository->addServer(
                QStringLiteral("prem-edit"),
                buildPremiumServerJson(QStringLiteral("Amnezia Premium"),
                                       buildSampleXrayConfig(QStringLiteral("127.0.0.1"), QStringLiteral("chrome"))),
                serverConfigUtils::ConfigType::AmneziaPremiumV2);

        FakeLocalProxyController controller(m_serversRepository, m_appSettingsRepository, nullptr);
        controller.apiStartResult = false;

        QVERIFY(controller.enable(serverId, 10810));
        QCOMPARE(controller.startCount, 1);
        QCOMPARE(controller.stopCount, 0);

        controller.onServerEdited(serverId);
        QVERIFY(controller.isEnabled());
        QCOMPARE(controller.startCount, 2);
        QCOMPARE(controller.stopCount, 1);
    }

    void enableReturnsFalseWhenXrayStartFails()
    {
        const QString serverId = m_serversRepository->addServer(
                QStringLiteral("prem-fail"),
                buildPremiumServerJson(QStringLiteral("Amnezia Premium"),
                                       buildSampleXrayConfig(QStringLiteral("127.0.0.1"), QStringLiteral("chrome"))),
                serverConfigUtils::ConfigType::AmneziaPremiumV2);

        FakeLocalProxyController controller(m_serversRepository, m_appSettingsRepository, nullptr);
        controller.xrayStartResult = false;

        QSignalSpy failedSpy(&controller, &LocalProxyController::startFailed);

        QVERIFY(!controller.enable(serverId, 10810));
        QVERIFY(!controller.isEnabled());
        QCOMPARE(controller.activePort(), 0);
        QCOMPARE(failedSpy.count(), 1);
    }

    void sanitizesCachedXrayConfigBeforeStart()
    {
        const QString serverId = m_serversRepository->addServer(
                QStringLiteral("prem-sanitize"),
                buildPremiumServerJson(QStringLiteral("Amnezia Premium"),
                                       buildSampleXrayConfig(QString::fromLatin1(protocols::xray::defaultLocalAddr),
                                                             QStringLiteral("Mozilla/5.0"))),
                serverConfigUtils::ConfigType::AmneziaPremiumV2);

        FakeLocalProxyController controller(m_serversRepository, m_appSettingsRepository, nullptr);

        QVERIFY(controller.enable(serverId, 10812));

        const QJsonObject started = QJsonDocument::fromJson(controller.lastStartedConfig.toUtf8()).object();
        const QJsonObject inbound = started.value(QStringLiteral("inbounds")).toArray().at(0).toObject();
        const QJsonObject outbound = started.value(QStringLiteral("outbounds")).toArray().at(0).toObject();
        const QString fingerprint = outbound.value(QStringLiteral("streamSettings"))
                                            .toObject()
                                            .value(QStringLiteral("realitySettings"))
                                            .toObject()
                                            .value(QStringLiteral("fingerprint"))
                                            .toString();

        QCOMPARE(inbound.value(QStringLiteral("listen")).toString(),
                 QString::fromLatin1(protocols::xray::defaultLocalListenAddr));
        QCOMPARE(inbound.value(QStringLiteral("port")).toInt(), 10812);
        QCOMPARE(fingerprint, QString::fromLatin1(protocols::xray::defaultFingerprint));
    }

    void rejectsConfigWithoutInbounds()
    {
        const QString serverId = m_serversRepository->addServer(
                QStringLiteral("prem-no-inbounds"),
                buildPremiumServerJson(QStringLiteral("Amnezia Premium"), QJsonObject {}),
                serverConfigUtils::ConfigType::AmneziaPremiumV2);

        FakeLocalProxyController controller(m_serversRepository, m_appSettingsRepository, nullptr);
        QSignalSpy failedSpy(&controller, &LocalProxyController::startFailed);

        QVERIFY(!controller.enable(serverId, 10810));
        QVERIFY(!controller.isEnabled());
        QCOMPARE(controller.activePort(), 0);
        QCOMPARE(failedSpy.count(), 1);
    }
};

QTEST_MAIN(TestLocalProxyController)
#include "testLocalProxyController.moc"
