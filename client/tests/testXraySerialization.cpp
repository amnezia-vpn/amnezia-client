#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QSignalSpy>
#include <QTest>
#include <QUuid>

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

    void flattenServerSettingsWithoutOutbounds()
    {
        QJsonObject config { { "log", QJsonObject { { "loglevel", "warning" } } } };
        serialization::outbounds::FlattenServerSettings(config);

        QVERIFY(!config.contains("outbounds"));
    }

    void builtinDnsTagsUntaggedConfig()
    {
        QJsonObject config { { "inbounds", QJsonArray { socksInbound() } },
                             { "outbounds", QJsonArray { vlessOutbound() } } };

        serialization::dns::RouteSocksDnsToBuiltinResolver(config, { "1.1.1.1", "1.0.0.1" });

        QCOMPARE(config["inbounds"].toArray().at(0).toObject().value("tag").toString(), QString("socks-in"));
        const QJsonArray outbounds = config["outbounds"].toArray();
        QCOMPARE(outbounds.size(), 2);
        QCOMPARE(outbounds.at(0).toObject().value("tag").toString(), QString("proxy"));

        const QJsonObject dnsOutbound = outbounds.at(1).toObject();
        QCOMPARE(dnsOutbound.value("protocol").toString(), QString("dns"));
        QCOMPARE(dnsOutbound.value("tag").toString(), QString("builtin-dns-out"));
        QCOMPARE(dialerProxyOf(dnsOutbound), QString("proxy"));
        const QJsonArray dnsRules = dnsOutbound["settings"].toObject().value("rules").toArray();
        QCOMPARE(dnsRules.size(), 3);
        QCOMPARE(dnsRules.at(0).toObject().value("action").toString(), QString("hijack"));
        QCOMPARE(dnsRules.at(1).toObject().value("action").toString(), QString("return"));
        QCOMPARE(dnsRules.at(2).toObject(), QJsonObject({ { "action", "direct" } }));

        const QJsonArray rules = config["routing"].toObject().value("rules").toArray();
        QCOMPARE(rules.size(), 2);
        QCOMPARE(rules.at(0).toObject().value("inboundTag").toArray(), QJsonArray { "socks-in" });
        QCOMPARE(rules.at(0).toObject().value("ip").toArray(), QJsonArray({ "1.1.1.1", "1.0.0.1" }));
        QCOMPARE(rules.at(0).toObject().value("port").toString(), QString("53"));
        QCOMPARE(rules.at(0).toObject().value("network").toString(), QString("udp"));
        QCOMPARE(rules.at(0).toObject().value("outboundTag").toString(), QString("builtin-dns-out"));
        QCOMPARE(rules.at(1).toObject().value("inboundTag").toArray(), QJsonArray { "builtin-dns" });
        QCOMPARE(rules.at(1).toObject().value("outboundTag").toString(), QString("proxy"));

        const QJsonObject dns = config["dns"].toObject();
        QCOMPARE(dns.value("tag").toString(), QString("builtin-dns"));
        QCOMPARE(dns.value("servers").toArray(), QJsonArray({ "1.1.1.1", "1.0.0.1" }));
    }

    void builtinDnsAvoidsTakenTags()
    {
        QJsonObject http { { "protocol", "http" }, { "tag", "socks-in" } };
        QJsonObject other = vlessOutbound();
        other["tag"] = "proxy";
        QJsonObject config { { "inbounds", QJsonArray { socksInbound(), http } },
                             { "outbounds",
                               QJsonArray { vlessOutbound(), other,
                                            QJsonObject { { "protocol", "freedom" }, { "tag", "builtin-dns-out" } } } } };

        serialization::dns::RouteSocksDnsToBuiltinResolver(config, { "1.1.1.1" });

        QCOMPARE(config["inbounds"].toArray().at(0).toObject().value("tag").toString(), QString("socks-in-2"));
        const QJsonArray outbounds = config["outbounds"].toArray();
        QCOMPARE(outbounds.at(0).toObject().value("tag").toString(), QString("proxy-2"));
        QCOMPARE(outbounds.last().toObject().value("tag").toString(), QString("builtin-dns-out-2"));
        QCOMPARE(dialerProxyOf(outbounds.last().toObject()), QString("proxy-2"));
    }

    void builtinDnsFollowsInboundRuleWhenDirectIsFirst()
    {
        QJsonObject proxy = vlessOutbound();
        proxy["tag"] = "proxy";
        const QJsonArray userRules {
            QJsonObject { { "type", "field" },
                          { "inboundTag", QJsonArray { "in" } },
                          { "domain", QJsonArray { "geosite:ru" } },
                          { "outboundTag", "direct" } },
            QJsonObject { { "type", "field" }, { "inboundTag", QJsonArray { "in" } }, { "outboundTag", "proxy" } },
        };
        QJsonObject config { { "inbounds", QJsonArray { socksInbound("in") } },
                             { "outbounds",
                               QJsonArray { QJsonObject { { "protocol", "freedom" }, { "tag", "direct" } }, proxy } },
                             { "routing", QJsonObject { { "rules", userRules } } } };

        serialization::dns::RouteSocksDnsToBuiltinResolver(config, { "1.1.1.1" });

        const QJsonArray rules = config["routing"].toObject().value("rules").toArray();
        QCOMPARE(rules.size(), 4);
        QCOMPARE(rules.at(1).toObject().value("outboundTag").toString(), QString("proxy"));
        QCOMPARE(rules.at(2).toObject(), userRules.at(0).toObject());
        QCOMPARE(rules.at(3).toObject(), userRules.at(1).toObject());
        QCOMPARE(dialerProxyOf(config["outbounds"].toArray().last().toObject()), QString("proxy"));
    }

    void builtinDnsIgnoresRulesThatCannotCatchDns()
    {
        QJsonObject proxy = vlessOutbound();
        proxy["tag"] = "proxy";
        const QJsonArray userRules {
            QJsonObject { { "type", "field" }, { "inboundTag", QJsonArray { "other" } }, { "outboundTag", "direct" } },
            QJsonObject { { "type", "field" }, { "network", "tcp" }, { "outboundTag", "direct" } },
            QJsonObject { { "type", "field" }, { "port", "80,443" }, { "outboundTag", "direct" } },
        };
        QJsonObject config { { "inbounds", QJsonArray { socksInbound("in") } },
                             { "outbounds",
                               QJsonArray { proxy, QJsonObject { { "protocol", "freedom" }, { "tag", "direct" } } } },
                             { "routing", QJsonObject { { "rules", userRules } } } };

        serialization::dns::RouteSocksDnsToBuiltinResolver(config, { "1.1.1.1" });

        QVERIFY(config.contains("dns"));
        QCOMPARE(dialerProxyOf(config["outbounds"].toArray().last().toObject()), QString("proxy"));
    }

    void builtinDnsKeepsPrivateIpRuleForPublicDns()
    {
        QJsonObject proxy = vlessOutbound();
        proxy["tag"] = "proxy";
        const QJsonArray userRules {
            QJsonObject { { "type", "field" }, { "ip", QJsonArray { "geoip:private" } }, { "outboundTag", "direct" } },
            QJsonObject { { "type", "field" }, { "inboundTag", "in" }, { "outboundTag", "proxy" } },
        };
        QJsonObject config { { "inbounds", QJsonArray { socksInbound("in") } },
                             { "outbounds",
                               QJsonArray { QJsonObject { { "protocol", "freedom" }, { "tag", "direct" } }, proxy } },
                             { "routing", QJsonObject { { "rules", userRules } } } };

        serialization::dns::RouteSocksDnsToBuiltinResolver(config, { "1.1.1.1" });

        QVERIFY(config.contains("dns"));
        QCOMPARE(dialerProxyOf(config["outbounds"].toArray().last().toObject()), QString("proxy"));
    }

    void builtinDnsFollowsCatchAllRule()
    {
        QJsonObject proxy = vlessOutbound();
        proxy["tag"] = "proxy";
        const QJsonArray userRules {
            QJsonObject { { "type", "field" }, { "protocol", QJsonArray { "bittorrent" } }, { "outboundTag", "direct" } },
            QJsonObject { { "type", "field" }, { "network", "tcp,udp" }, { "outboundTag", "proxy" } },
        };
        QJsonObject config { { "inbounds", QJsonArray { socksInbound("in") } },
                             { "outbounds",
                               QJsonArray { QJsonObject { { "protocol", "freedom" }, { "tag", "direct" } }, proxy } },
                             { "routing", QJsonObject { { "rules", userRules } } } };

        serialization::dns::RouteSocksDnsToBuiltinResolver(config, { "1.1.1.1" });

        QVERIFY(config.contains("dns"));
        QCOMPARE(dialerProxyOf(config["outbounds"].toArray().last().toObject()), QString("proxy"));
    }

    void builtinDnsSkipsUnsupportedConfigs_data()
    {
        QTest::addColumn<QJsonObject>("config");
        QTest::addColumn<QStringList>("servers");

        const QJsonArray inbounds { socksInbound("in") };
        const QJsonArray outbounds { vlessOutbound() };

        QTest::newRow("own dns section") << QJsonObject { { "inbounds", inbounds },
                                                          { "outbounds", outbounds },
                                                          { "dns",
                                                            QJsonObject { { "servers", QJsonArray { "8.8.8.8" } } } } }
                                         << QStringList { "1.1.1.1" };
        QTest::newRow("socks routed to balancer")
                << QJsonObject { { "inbounds", inbounds },
                                 { "outbounds", outbounds },
                                 { "routing",
                                   QJsonObject { { "rules",
                                                   QJsonArray { QJsonObject { { "type", "field" },
                                                                              { "inboundTag", QJsonArray { "in" } },
                                                                              { "balancerTag", "b" } } } } } } }
                << QStringList { "1.1.1.1" };
        QTest::newRow("dns outbound first") << QJsonObject {
            { "inbounds", inbounds },
            { "outbounds", QJsonArray { QJsonObject { { "protocol", "dns" }, { "tag", "dns-out" } }, vlessOutbound() } }
        } << QStringList { "1.1.1.1" };
        QTest::newRow("no socks inbound")
                << QJsonObject { { "inbounds", QJsonArray { QJsonObject { { "protocol", "http" } } } },
                                 { "outbounds", outbounds } }
                << QStringList { "1.1.1.1" };
        QTest::newRow("no dns servers") << QJsonObject { { "inbounds", inbounds }, { "outbounds", outbounds } }
                                        << QStringList { };

        QJsonObject proxy = vlessOutbound();
        proxy["tag"] = "proxy";
        const QJsonObject direct { { "protocol", "freedom" }, { "tag", "direct" } };
        const QJsonObject wholeInboundToProxy { { "type", "field" },
                                                { "inboundTag", QJsonArray { "in" } },
                                                { "outboundTag", "proxy" } };
        QTest::newRow("udp rule before whole inbound rule")
                << QJsonObject { { "inbounds", inbounds },
                                 { "outbounds", QJsonArray { proxy, direct } },
                                 { "routing",
                                   QJsonObject { { "rules",
                                                   QJsonArray { QJsonObject { { "type", "field" },
                                                                              { "inboundTag", QJsonArray { "in" } },
                                                                              { "network", "udp" },
                                                                              { "outboundTag", "direct" } },
                                                                wholeInboundToProxy } } } } }
                << QStringList { "1.1.1.1" };
        QTest::newRow("dns port rule without inbound tag")
                << QJsonObject { { "inbounds", inbounds },
                                 { "outbounds", QJsonArray { direct, proxy } },
                                 { "routing",
                                   QJsonObject { { "rules",
                                                   QJsonArray { QJsonObject { { "type", "field" },
                                                                              { "port", "53" },
                                                                              { "outboundTag", "proxy" } } } } } } }
                << QStringList { "1.1.1.1" };
        QTest::newRow("freedom by default")
                << QJsonObject { { "inbounds", inbounds }, { "outbounds", QJsonArray { direct, proxy } } }
                << QStringList { "1.1.1.1" };
        QTest::newRow("blackhole by default")
                << QJsonObject { { "inbounds", inbounds },
                                 { "outbounds",
                                   QJsonArray { QJsonObject { { "protocol", "blackhole" }, { "tag", "block" } }, proxy } } }
                << QStringList { "1.1.1.1" };
        QTest::newRow("udp rule as array")
                << QJsonObject { { "inbounds", inbounds },
                                 { "outbounds", QJsonArray { proxy, direct } },
                                 { "routing",
                                   QJsonObject { { "rules",
                                                   QJsonArray { QJsonObject { { "type", "field" },
                                                                              { "network", QJsonArray { "udp" } },
                                                                              { "outboundTag", "direct" } } } } } } }
                << QStringList { "1.1.1.1" };
        QTest::newRow("private ip rule catches private dns")
                << QJsonObject { { "inbounds", inbounds },
                                 { "outbounds", QJsonArray { proxy, direct } },
                                 { "routing",
                                   QJsonObject { { "rules",
                                                   QJsonArray { QJsonObject { { "type", "field" },
                                                                              { "ip", QJsonArray { "geoip:private" } },
                                                                              { "outboundTag", "direct" } } } } } } }
                << QStringList { "172.29.172.254" };
        QTest::newRow("whole inbound rule to freedom")
                << QJsonObject { { "inbounds", inbounds },
                                 { "outbounds", QJsonArray { proxy, direct } },
                                 { "routing",
                                   QJsonObject { { "rules",
                                                   QJsonArray { QJsonObject { { "type", "field" },
                                                                              { "inboundTag", QJsonArray { "in" } },
                                                                              { "outboundTag", "direct" } } } } } } }
                << QStringList { "1.1.1.1" };
    }

    void builtinDnsSkipsUnsupportedConfigs()
    {
        QFETCH(QJsonObject, config);
        QFETCH(QStringList, servers);

        QJsonObject result = config;
        serialization::dns::RouteSocksDnsToBuiltinResolver(result, servers);

        QCOMPARE(result, config);
    }

private:
    static QJsonObject socksInbound(const QString &tag = { })
    {
        QJsonObject inbound { { "protocol", "socks" },
                              { "listen", "127.0.0.1" },
                              { "port", 10808 },
                              { "settings", QJsonObject { { "udp", true } } } };
        if (!tag.isEmpty()) {
            inbound["tag"] = tag;
        }
        return inbound;
    }

    static QString dialerProxyOf(const QJsonObject &outbound)
    {
        return outbound["streamSettings"].toObject()["sockopt"].toObject().value("dialerProxy").toString();
    }

    static QJsonObject vlessOutbound()
    {
        return QJsonObject { { "protocol", "vless" },
                             { "settings",
                               QJsonObject { { "address", "203.0.113.1" },
                                             { "port", 443 },
                                             { "id", "00000000-0000-0000-0000-000000000000" } } } };
    }
};

QTEST_MAIN(TestXraySerialization)
#include "testXraySerialization.moc"
