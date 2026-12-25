#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QSignalSpy>
#include <QUuid>
#include <QTest>

#include "utils/testCoreController.h"
#include "core/models/serverDescription.h"
#include "core/utils/serialization/serialization.h"
#include "core/utils/utilities.h"
#include "secureQSettings.h"
#include "utils/testUtils.h"
#include "vpnConnection.h"

using namespace amnezia;
using namespace amnezia::test;

class TestXraySerialization : public QObject
{
    Q_OBJECT

private:
    TestCoreController *m_coreController;
    SecureQSettings *m_settings;

    QJsonObject extractXrayConfig(const QString &data, ConfigTypes configType, const QString &description = "") const
    {
        QJsonParseError parserErr;
        QJsonDocument jsonConf = QJsonDocument::fromJson(data.toLocal8Bit(), &parserErr);

        QJsonObject xrayVpnConfig;
        xrayVpnConfig[configKey::config] = jsonConf.toJson().constData();
        QJsonObject lastConfig;
        lastConfig[configKey::lastConfig] = jsonConf.toJson().constData();
        lastConfig[configKey::isThirdPartyConfig] = true;

        QJsonObject containers;
        if (configType == ConfigTypes::ShadowSocks) {
            containers.insert(configKey::ssxray, QJsonValue(lastConfig));
            containers.insert(configKey::container, QJsonValue(configKey::amneziaSsxray));
        } else {
            containers.insert(configKey::container, QJsonValue(configKey::amneziaXray));
            containers.insert(configKey::xray, QJsonValue(lastConfig));
        }

        QJsonArray arr;
        arr.push_back(containers);

        QString hostName;

        const static QRegularExpression hostNameRegExp("\"address\":\\s*\"([^\"]+)");
        QRegularExpressionMatch hostNameMatch = hostNameRegExp.match(data);
        if (hostNameMatch.hasMatch()) {
            hostName = hostNameMatch.captured(1);
        }

        QJsonObject config;
        config[configKey::containers] = arr;
        config[configKey::defaultContainer] =
                (configType == ConfigTypes::ShadowSocks) ? configKey::amneziaSsxray : configKey::amneziaXray;
        if (description.isEmpty()) {
            config[configKey::description] = m_coreController->m_serversRepository->nextAvailableServerName();
        } else {
            config[configKey::description] = description;
        }
        config[configKey::hostName] = hostName;

        return config;
    }

private slots:
    void initTestCase()
    {
        QString testOrg = "AmneziaVPN-Test-" + QUuid::createUuid().toString();
        m_settings = new SecureQSettings(testOrg, "amnezia-client", nullptr, false);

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
        if (m_coreController->m_serversModel) {
            m_coreController->m_serversModel->updateModel(QVector<ServerDescription>(), QString{});
        }
    }

    void testVless()
    {
        const QString configData = getEnvValue("THIRD_PARTY_VLESS_IMPORT_DATA");
        if (!isEnvValueConfigured(configData)) {
            QSKIP("THIRD_PARTY_VLESS_IMPORT_DATA is not configured");
        }

        ImportController::ImportResult importResult;
        m_coreController->m_importCoreController->extractConfigFromData(configData);

        QString config = configData;
        QString prefix;
        QString errormsg;
        ConfigTypes configType = ConfigTypes::Invalid;

        if (config.startsWith("vless://")) {
            configType = ConfigTypes::Xray;
            importResult.config = extractXrayConfig(
                Utils::JsonToString(serialization::vless::Deserialize(config, &prefix, &errormsg), QJsonDocument::JsonFormat::Compact),
                configType, prefix);
            QVERIFY2(!importResult.config.empty(), "Config shouldn't be empty");
        } else {
            QSKIP("Config not starts with vless://");
        }

        QCOMPARE(importResult.config, config);
    }

    void testVmessNew()
    {
        const QString configData = getEnvValue("THIRD_PARTY_VMESS_NEW_IMPORT_DATA");
        if (!isEnvValueConfigured(configData)) {
            QSKIP("THIRD_PARTY_VMESS_NEW_IMPORT_DATA is not configured");
        }

        QString clientName = "Test Client (vmess_new deserialization)";

        ImportController::ImportResult importResult;
        
        m_coreController->m_importCoreController->extractConfigFromData(configData);

        QString config = configData;
        QString prefix;
        QString errormsg;
        ConfigTypes configType = ConfigTypes::Invalid;

        if (config.startsWith("vmess://") && config.contains("@")) {
            configType = ConfigTypes::Xray;
            importResult.config = extractXrayConfig(
                Utils::JsonToString(serialization::vmess_new::Deserialize(config, &prefix, &errormsg), QJsonDocument::JsonFormat::Compact),
                configType, prefix);
            QVERIFY2(!importResult.config.empty(), "Config shouldn't be empty");
        } else {
            QSKIP("Config not starts with vmess:// or not contain @");
        }

        QCOMPARE(importResult.config, config);
    }

    void testVmess()
    {
        const QString configData = getEnvValue("THIRD_PARTY_VMESS_IMPORT_DATA");
        if (!isEnvValueConfigured(configData)) {
            QSKIP("THIRD_PARTY_VMESS_IMPORT_DATA is not configured");
        }

        QString clientName = "Test Client (vmess deserialization)";

        ImportController::ImportResult importResult;

        m_coreController->m_importCoreController->extractConfigFromData(configData);

        QString config = configData;
        QString prefix;
        QString errormsg;
        ConfigTypes configType = ConfigTypes::Invalid;

        if (config.startsWith("vmess://")) {
            configType = ConfigTypes::Xray;
            importResult.config = extractXrayConfig(
                Utils::JsonToString(serialization::vmess::Deserialize(config, &prefix, &errormsg), QJsonDocument::JsonFormat::Compact),
                configType, prefix);
            QVERIFY2(!importResult.config.empty(), "Config shouldn't be empty");
        } else {
            QSKIP("Config not starts with vmess://");
        }

        QCOMPARE(importResult.config, config);
    }

    void testTrojan()
    {
        const QString configData = getEnvValue("THIRD_PARTY_TROJAN_IMPORT_DATA");
        if (!isEnvValueConfigured(configData)) {
            QSKIP("THIRD_PARTY_TROJAN_IMPORT_DATA is not configured");
        }

        QString clientName = "Test Client (trojan deserialization)";

        ImportController::ImportResult importResult;

        m_coreController->m_importCoreController->extractConfigFromData(configData);

        QString config = configData;
        QString prefix;
        QString errormsg;
        ConfigTypes configType = ConfigTypes::Invalid;

        if (config.startsWith("trojan://")) {
            configType = ConfigTypes::Xray;
            importResult.config = extractXrayConfig(
                Utils::JsonToString(serialization::trojan::Deserialize(config, &prefix, &errormsg), QJsonDocument::JsonFormat::Compact),
                configType, prefix);
            QVERIFY2(!importResult.config.empty(), "Config shouldn't be empty");
        } else {
            QSKIP("Config not starts with trojan://");
        }

        QCOMPARE(importResult.config, config);
    }

    void testSS()
    {
        const QString configData = getEnvValue("THIRD_PARTY_SHADOWSOCKS_IMPORT_DATA");
        if (!isEnvValueConfigured(configData)) {
            QSKIP("THIRD_PARTY_SHADOWSOCKS_IMPORT_DATA is not configured");
        }

        QString clientName = "Test Client (ss deserialization)";

        ImportController::ImportResult importResult;

        m_coreController->m_importCoreController->extractConfigFromData(configData);

        QString config = configData;
        QString prefix;
        QString errormsg;
        ConfigTypes configType = ConfigTypes::Invalid;

        if (config.startsWith("ss://") && !config.contains("plugin=")) {
            configType = ConfigTypes::ShadowSocks;
            importResult.config = extractXrayConfig(
                Utils::JsonToString(serialization::ss::Deserialize(config, &prefix, &errormsg), QJsonDocument::JsonFormat::Compact),
                configType, prefix);
            QVERIFY2(!importResult.config.empty(), "Config shouldn't be empty");
        } else {
            QSKIP("Config not starts with ss:// or contain plugin=");
        }

        QCOMPARE(importResult.config, config);
    }

    void testSSd()
    {
        const QString configData = getEnvValue("THIRD_PARTY_SHADOWSOCKS_SUBSCRIPTION_IMPORT_DATA");
        if (!isEnvValueConfigured(configData)) {
            QSKIP("THIRD_PARTY_SHADOWSOCKS_SUBSCRIPTION_IMPORT_DATA is not configured");
        }

        QString clientName = "Test Client (ssd deserialization)";

        ImportController::ImportResult importResult;

        m_coreController->m_importCoreController->extractConfigFromData(configData);

        QString config = configData;
        QString prefix;
        QString errormsg;
        ConfigTypes configType = ConfigTypes::Invalid;

        if (config.startsWith("ssd://")) {
            QStringList tmp;
            QList<std::pair<QString, QJsonObject>> servers = serialization::ssd::Deserialize(config, &prefix, &tmp);
            configType = ConfigTypes::ShadowSocks;
            // Took only first config from list
            if (!servers.isEmpty()) {
                importResult.config = extractXrayConfig(servers.first().first, configType);
            }
            if (!importResult.config.empty()) {
                importResult.configType = configType;
            }
            QVERIFY2(!importResult.config.empty(), "Config shouldn't be empty");
        } else {
            QSKIP("Config not starts with ssd://");
        }

        QCOMPARE(importResult.config, config);
    }

    void flattenServerSettings_data()
    {
        QTest::addColumn<QJsonObject>("outbound");
        QTest::addColumn<QJsonObject>("expectedSettings");

        const QJsonObject vlessUser { { "id", "11111111-2222-4333-8444-555555555555" },
                                      { "encryption", "none" },
                                      { "flow", "xtls-rprx-vision" } };
        QTest::newRow("vless vnext")
                << QJsonObject { { "protocol", "vless" },
                                 { "settings",
                                   QJsonObject { { "vnext",
                                                   QJsonArray { QJsonObject { { "address", "203.0.113.10" },
                                                                              { "port", 443 },
                                                                              { "users", QJsonArray { vlessUser } } } } } } } }
                << QJsonObject { { "address", "203.0.113.10" },
                                 { "port", 443 },
                                 { "id", "11111111-2222-4333-8444-555555555555" },
                                 { "encryption", "none" },
                                 { "flow", "xtls-rprx-vision" } };
        QTest::newRow("trojan servers")
                << QJsonObject { { "protocol", "trojan" },
                                 { "settings",
                                   QJsonObject { { "servers",
                                                   QJsonArray { QJsonObject { { "address", "203.0.113.10" },
                                                                              { "port", 443 },
                                                                              { "password", "secret" } } } } } } }
                << QJsonObject { { "address", "203.0.113.10" }, { "port", 443 }, { "password", "secret" } };
        QTest::newRow("socks servers with users")
                << QJsonObject { { "protocol", "socks" },
                                 { "settings",
                                   QJsonObject { { "servers",
                                                   QJsonArray { QJsonObject {
                                                           { "address", "203.0.113.10" },
                                                           { "port", 1080 },
                                                           { "users", QJsonArray { QJsonObject { { "user", "u" },
                                                                                                 { "pass", "p" } } } } } } } } } }
                << QJsonObject { { "address", "203.0.113.10" }, { "port", 1080 }, { "user", "u" }, { "pass", "p" } };
        QTest::newRow("already flat")
                << QJsonObject { { "protocol", "vless" },
                                 { "settings", QJsonObject { { "address", "203.0.113.10" }, { "port", 443 } } } }
                << QJsonObject { { "address", "203.0.113.10" }, { "port", 443 } };
        QTest::newRow("dns servers untouched")
                << QJsonObject { { "protocol", "dns" },
                                 { "settings", QJsonObject { { "servers", QJsonArray { "1.1.1.1" } } } } }
                << QJsonObject { { "servers", QJsonArray { "1.1.1.1" } } };
    }

    void flattenServerSettings()
    {
        QFETCH(QJsonObject, outbound);
        QFETCH(QJsonObject, expectedSettings);

        QJsonObject config { { "outbounds", QJsonArray { outbound } } };
        serialization::outbounds::FlattenServerSettings(config);

        QCOMPARE(config.value("outbounds").toArray().at(0).toObject().value("settings").toObject(), expectedSettings);
    }

    void flattenServerSettingsText()
    {
        const QString config = QStringLiteral(
                R"({"outbounds":[{"protocol":"vless","settings":{"vnext":[{"address":"203.0.113.10","port":443,"users":[{"id":"u"}]}]}}]})");
        const QString flat = serialization::outbounds::FlattenServerSettings(config);

        QCOMPARE(QJsonDocument::fromJson(flat.toUtf8()).object(),
                 QJsonDocument::fromJson(
                         R"({"outbounds":[{"protocol":"vless","settings":{"address":"203.0.113.10","port":443,"id":"u"}}]})")
                         .object());
        QCOMPARE(serialization::outbounds::FlattenServerSettings(QStringLiteral("not json")), QStringLiteral("not json"));
    }

    void flattenServerSettingsWithoutOutbounds()
    {
        QJsonObject config { { "log", QJsonObject { { "loglevel", "warning" } } } };
        serialization::outbounds::FlattenServerSettings(config);

        QVERIFY(!config.contains("outbounds"));
    }
};

QTEST_MAIN(TestXraySerialization)
#include "testXraySerialization.moc"
