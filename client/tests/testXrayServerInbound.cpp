#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

#include "core/models/protocols/xrayInbound.h"
#include "core/models/protocols/xrayProtocolConfig.h"
#include "utils/xrayMatrix.h"

using namespace amnezia;

namespace
{
    XrayServerConfig fullyConfigured()
    {
        XrayServerConfig c;
        c.port = "444";
        c.transportProto = "tcp";
        c.site = "dest.example.com";
        c.security = "reality";
        c.flow = "xtls-rprx-vision";
        c.sni = "sni.example.com";
        c.alpn = "h2";
        c.fingerprint = "firefox";
        c.transport = "xhttp";

        c.xhttp.mode = "Stream-up";
        c.xhttp.host = "host.example.com";
        c.xhttp.path = "/p";
        c.xhttp.uplinkMethod = "PUT";
        c.xhttp.uplinkChunkSize = "4096";
        c.xhttp.sessionPlacement = "Query";
        c.xhttp.sessionKey = "sid";
        c.xhttp.seqPlacement = "Query";
        c.xhttp.seqKey = "page";
        c.xhttp.uplinkDataPlacement = "Auto";
        c.xhttp.uplinkDataKey = "x_data";
        c.xhttp.scMaxBufferedPosts = "77";
        c.xhttp.scMaxEachPostBytesMin = "1000";
        c.xhttp.scMaxEachPostBytesMax = "2000";
        c.xhttp.scMinPostsIntervalMsMin = "30";
        c.xhttp.scMinPostsIntervalMsMax = "60";
        c.xhttp.scStreamUpServerSecsMin = "5";
        c.xhttp.scStreamUpServerSecsMax = "9";

        c.xhttp.xPadding.bytesMin = "100";
        c.xhttp.xPadding.bytesMax = "1000";
        c.xhttp.xPadding.key = "_dc";
        c.xhttp.xPadding.header = "Referer";
        c.xhttp.xPadding.placement = "Query in header";
        c.xhttp.xPadding.method = "Tokenish";

        c.xhttp.xmux.maxConcurrencyMin = "16";
        c.xhttp.xmux.maxConcurrencyMax = "32";
        c.xhttp.xmux.hKeepAlivePeriod = "45";
        return c;
    }

    XrayServerInboundInputs inboundInputs()
    {
        XrayServerInboundInputs in;
        in.clients = QJsonArray { QJsonObject { { "id", "11111111-2222-3333-4444-555555555555" },
                                                { "flow", "xtls-rprx-vision" } } };
        in.realityPrivateKey = "private-key";
        in.realityShortId = "shortid";
        return in;
    }

    QString compact(const QJsonObject &obj)
    {
        return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    }

    QJsonObject amneziaDnsRule()
    {
        return {
            { "action", "allow" }, { "network", "tcp,udp" }, { "port", "53" }, { "ip", QJsonArray { "172.29.172.254" } }
        };
    }

    QJsonArray clientsWithIds(const QStringList &ids)
    {
        QJsonArray clients;
        for (const QString &id : ids)
            clients.append(QJsonObject { { "id", id } });
        return clients;
    }

    QJsonObject foreignInbound()
    {
        return { { "tag", "admin" },
                 { "port", 1080 },
                 { "protocol", "socks" },
                 { "settings", QJsonObject { { "clients", clientsWithIds({ "foreign" }) } } } };
    }

    QJsonObject serverJsonEditedByAdmin()
    {
        QJsonObject serverJson = fullyConfigured().toServerInboundJson(inboundInputs());
        const QJsonArray ownInbounds = serverJson.value("inbounds").toArray();
        serverJson["inbounds"] = QJsonArray { foreignInbound(), ownInbounds.first() };
        serverJson["log"] = QJsonObject { { "loglevel", "warning" } };
        serverJson["routing"] = QJsonObject { { "domainStrategy", "IPIfNonMatch" } };
        serverJson["outbounds"] = QJsonArray { QJsonObject { { "protocol", "blackhole" }, { "tag", "block" } },
                                               QJsonObject { { "protocol", "freedom" }, { "tag", "direct" } } };
        return serverJson;
    }
}

class TestXrayServerInbound : public QObject
{
    Q_OBJECT

private slots:
    void serverInboundCarriesNoDeviceSettings_data();
    void serverInboundCarriesNoDeviceSettings();
    void clientOutboundCarriesDeviceSettings();
    void serverInboundStillCarriesWhatTheServerListensWith();
    void freedomOutboundAllowsAmneziaDns();
    void amneziaDnsRuleIsAddedOnce();
    void savingKeepsForeignPartsOfServerJson();
    void inboundIsAddedWhenServerJsonHasNone();
    void templateWithoutShortIdsStaysWithoutThem();
    void clientsComeFromTheVlessInbound();
    void serverJsonWithoutVlessIsRejected();
    void fingerprintUpdateMatchesRebuiltClient_data();
    void fingerprintUpdateMatchesRebuiltClient();
    void rebuildFromServerLosesOnlyDeviceSettings();
    void realityIsDowngradedOnlyForMkcp_data();
    void realityIsDowngradedOnlyForMkcp();
    void udp443FlowStaysOnTheDevice();
    void mkcpTlsOutboundHasNoFingerprint();
    void xhttpPathGetsLeadingSlash();
    void emptyRangeStaysCoreDefault();
    void halfEmptyRangeUsesCoreDefault();
    void missingPaddingKeysUseCoreDefaults_data();
    void missingPaddingKeysUseCoreDefaults();
};

void TestXrayServerInbound::serverInboundCarriesNoDeviceSettings_data()
{
    QTest::addColumn<QString>("key");

    QTest::newRow("uplinkHTTPMethod") << QStringLiteral("uplinkHTTPMethod");
    QTest::newRow("uplinkChunkSize") << QStringLiteral("uplinkChunkSize");
    QTest::newRow("scMinPostsIntervalMs") << QStringLiteral("scMinPostsIntervalMs");
    QTest::newRow("xmux") << QStringLiteral("xmux");
    QTest::newRow("fingerprint") << QStringLiteral("fingerprint");
}

void TestXrayServerInbound::serverInboundCarriesNoDeviceSettings()
{
    QFETCH(QString, key);

    const QString inbound = compact(fullyConfigured().toServerInboundJson(inboundInputs()));

    QVERIFY2(!inbound.contains(QStringLiteral("\"%1\"").arg(key)),
             qPrintable(QStringLiteral("%1 must not reach server.json. It is a setting of this device: "
                                       "xray's inbound never reads it, so a copy there is a second "
                                       "source of truth. Inbound was: %2")
                                .arg(key, inbound)));
}

void TestXrayServerInbound::clientOutboundCarriesDeviceSettings()
{
    XrayProtocolConfig cfg;
    cfg.serverConfig = fullyConfigured();

    XrayClientOutboundInputs inputs;
    inputs.serverAddress = "203.0.113.10";
    inputs.clientId = "11111111-2222-3333-4444-555555555555";
    inputs.realityPublicKey = "public-key";
    inputs.realityShortId = "shortid";

    const QString outbound = compact(cfg.toClientOutboundJson(inputs));

    QVERIFY2(outbound.contains(QStringLiteral("\"uplinkHTTPMethod\":\"PUT\"")), qPrintable(outbound));
    QVERIFY2(outbound.contains(QStringLiteral("\"uplinkChunkSize\":4096")), qPrintable(outbound));
    QVERIFY2(outbound.contains(QStringLiteral("\"scMinPostsIntervalMs\":\"30-60\"")), qPrintable(outbound));
    QVERIFY2(outbound.contains(QStringLiteral("\"xmux\"")), qPrintable(outbound));
    QVERIFY2(outbound.contains(QStringLiteral("\"fingerprint\":\"firefox\"")), qPrintable(outbound));
}

void TestXrayServerInbound::serverInboundStillCarriesWhatTheServerListensWith()
{
    const QString inbound = compact(fullyConfigured().toServerInboundJson(inboundInputs()));

    QVERIFY2(inbound.contains(QStringLiteral("\"port\":444")), qPrintable(inbound));
    QVERIFY2(inbound.contains(QStringLiteral("\"network\":\"xhttp\"")), qPrintable(inbound));
    QVERIFY2(inbound.contains(QStringLiteral("\"security\":\"reality\"")), qPrintable(inbound));
    QVERIFY2(inbound.contains(QStringLiteral("\"host\":\"host.example.com\"")), qPrintable(inbound));
    QVERIFY2(inbound.contains(QStringLiteral("\"path\":\"/p\"")), qPrintable(inbound));
}

void TestXrayServerInbound::freedomOutboundAllowsAmneziaDns()
{
    const QJsonObject serverJson = fullyConfigured().toServerInboundJson(inboundInputs());
    const QJsonObject freedom = serverJson.value("outbounds").toArray().first().toObject();
    QCOMPARE(freedom.value("protocol").toString(), QStringLiteral("freedom"));

    const QJsonArray finalRules = freedom.value("settings").toObject().value("finalRules").toArray();
    QCOMPARE(finalRules.size(), 1);

    const QJsonObject rule = finalRules.first().toObject();
    QCOMPARE(rule.value("action").toString(), QStringLiteral("allow"));
    QCOMPARE(rule.value("network").toString(), QStringLiteral("tcp,udp"));
    QCOMPARE(rule.value("port").toString(), QStringLiteral("53"));
    QCOMPARE(rule.value("ip").toArray(), QJsonArray { QStringLiteral("172.29.172.254") });
}

void TestXrayServerInbound::amneziaDnsRuleIsAddedOnce()
{
    const QJsonObject adminRule { { "action", "block" }, { "ip", QJsonArray { "geoip:private" } } };
    const QJsonObject blackhole { { "protocol", "blackhole" }, { "tag", "block" } };
    const QJsonObject freedom {
        { "protocol", "freedom" },
        { "settings", QJsonObject { { "domainStrategy", "UseIPv4" }, { "finalRules", QJsonArray { adminRule } } } }
    };

    const QJsonArray updated = XrayServerConfig::withAmneziaDnsAllowed({ blackhole, freedom });
    QCOMPARE(updated.size(), 2);
    QCOMPARE(updated.first().toObject(), blackhole);

    const QJsonObject settings = updated.last().toObject().value("settings").toObject();
    const QJsonArray expectedRules { amneziaDnsRule(), adminRule };
    QCOMPARE(settings.value("domainStrategy").toString(), QStringLiteral("UseIPv4"));
    QCOMPARE(settings.value("finalRules").toArray(), expectedRules);
    QCOMPARE(XrayServerConfig::withAmneziaDnsAllowed(updated), updated);
}

void TestXrayServerInbound::savingKeepsForeignPartsOfServerJson()
{
    const QJsonObject current = serverJsonEditedByAdmin();
    XrayServerConfig changed = fullyConfigured();
    changed.port = "8443";

    xrayInbound::Secrets secrets;
    secrets.clients = clientsWithIds({ "11111111-2222-3333-4444-555555555555" });
    secrets.realityPrivateKey = "private-key";
    secrets.realityShortId = "abcd";
    const QJsonObject saved = xrayInbound::toServerJson(
            current, xrayInbound::parse(xrayInbound::templateFromServerConfig(changed)), secrets);

    QCOMPARE(saved.value("log"), current.value("log"));
    QCOMPARE(saved.value("routing"), current.value("routing"));

    const QJsonArray inbounds = saved.value("inbounds").toArray();
    QCOMPARE(inbounds.size(), 2);
    QCOMPARE(inbounds.first().toObject(), foreignInbound());
    QCOMPARE(inbounds.last().toObject().value("protocol").toString(), QStringLiteral("vless"));
    QCOMPARE(inbounds.last().toObject().value("port").toInt(), 8443);

    const QJsonArray outbounds = saved.value("outbounds").toArray();
    QCOMPARE(outbounds.size(), 2);
    QCOMPARE(outbounds.first().toObject().value("tag").toString(), QStringLiteral("block"));
    QCOMPARE(outbounds.last().toObject().value("tag").toString(), QStringLiteral("direct"));
    QCOMPARE(outbounds.last().toObject().value("settings").toObject().value("finalRules").toArray(),
             QJsonArray { amneziaDnsRule() });
}

void TestXrayServerInbound::inboundIsAddedWhenServerJsonHasNone()
{
    const QJsonObject inbound =
            xrayInbound::inboundFromServerJson(fullyConfigured().toServerInboundJson(inboundInputs()));
    QCOMPARE(xrayInbound::withInbound({}, inbound), fullyConfigured().toServerInboundJson(inboundInputs()));

    const QJsonObject onlyForeign { { "inbounds", QJsonArray { foreignInbound() } } };
    const QJsonArray expected { foreignInbound(), inbound };
    QCOMPARE(xrayInbound::withInbound(onlyForeign, inbound).value("inbounds").toArray(), expected);
}

void TestXrayServerInbound::templateWithoutShortIdsStaysWithoutThem()
{
    QJsonObject config {
        { "inbounds", QJsonArray { xrayInbound::parse(xrayInbound::templateFromServerConfig(fullyConfigured())) } }
    };
    xraytest::editSection(config, "inbounds", "realitySettings",
                          [](QJsonObject &reality) { reality.remove("shortIds"); });

    const QJsonObject saved = xrayInbound::toServerJson({}, xrayInbound::inboundFromServerJson(config), {});
    const QJsonObject reality =
            xrayInbound::inboundFromServerJson(saved).value("streamSettings").toObject().value("realitySettings").toObject();
    QVERIFY(!reality.isEmpty());
    QVERIFY(!reality.contains("shortIds"));
}

void TestXrayServerInbound::clientsComeFromTheVlessInbound()
{
    QJsonObject serverJson = serverJsonEditedByAdmin();
    const QJsonArray clients = XrayServerConfig::clientsFromServerInboundJson(serverJson);
    QCOMPARE(clients, inboundInputs().clients);

    XrayServerConfig rebuilt;
    QCOMPARE(XrayServerConfig::fromServerInboundJson(serverJson, rebuilt), XrayServerJsonStatus::Ok);
    QCOMPARE(rebuilt.port, QStringLiteral("444"));

    const QJsonArray changed = clientsWithIds({ "first", "second" });
    QCOMPARE(XrayServerConfig::setClientsInServerInboundJson(serverJson, changed), XrayServerJsonStatus::Ok);
    QCOMPARE(XrayServerConfig::clientsFromServerInboundJson(serverJson), changed);
    QCOMPARE(serverJson.value("inbounds").toArray().first().toObject(), foreignInbound());
}

void TestXrayServerInbound::serverJsonWithoutVlessIsRejected()
{
    QJsonObject serverJson { { "inbounds", QJsonArray { foreignInbound() } } };
    XrayServerConfig rebuilt;
    QCOMPARE(XrayServerConfig::fromServerInboundJson(serverJson, rebuilt), XrayServerJsonStatus::MissingVlessInbound);
    QCOMPARE(XrayServerConfig::setClientsInServerInboundJson(serverJson, {}), XrayServerJsonStatus::MissingVlessInbound);
    QVERIFY(XrayServerConfig::clientsFromServerInboundJson(serverJson).isEmpty());
}

void TestXrayServerInbound::fingerprintUpdateMatchesRebuiltClient_data()
{
    QTest::addColumn<QString>("transport");
    QTest::addColumn<QString>("security");
    QTest::addColumn<QString>("fingerprint");

    QTest::newRow("raw + reality") << "raw" << "reality" << "safari";
    QTest::newRow("xhttp + tls") << "xhttp" << "tls" << "safari";
    QTest::newRow("mkcp + tls has no fingerprint") << "mkcp" << "tls" << "safari";
    QTest::newRow("unsupported by reality") << "raw" << "reality" << "hellochrome_120";
}

void TestXrayServerInbound::fingerprintUpdateMatchesRebuiltClient()
{
    QFETCH(QString, transport);
    QFETCH(QString, security);
    QFETCH(QString, fingerprint);

    XrayProtocolConfig cfg;
    cfg.serverConfig = xraytest::baseConfig(transport, security, QString());
    cfg.serverConfig.fingerprint = "chrome";
    XrayClientConfig client;
    client.nativeConfig = compact(xraytest::clientJson(cfg.serverConfig));
    client.id = xraytest::clientId();
    cfg.setClientConfig(client);

    cfg.serverConfig.fingerprint = fingerprint;
    cfg.updateClientFingerprint();
    QCOMPARE(cfg.clientConfig->nativeConfig, compact(xraytest::clientJson(cfg.serverConfig)));
}

void TestXrayServerInbound::rebuildFromServerLosesOnlyDeviceSettings()
{
    const XrayServerConfig before = fullyConfigured();
    const QJsonObject inbound = before.toServerInboundJson(inboundInputs());

    XrayServerConfig rebuilt;
    QCOMPARE(XrayServerConfig::fromServerInboundJson(inbound, rebuilt), XrayServerJsonStatus::Ok);

    QCOMPARE(rebuilt.port, before.port);
    QCOMPARE(rebuilt.transport, before.transport);
    QCOMPARE(rebuilt.security, before.security);
    QCOMPARE(rebuilt.sni, before.sni);
    QCOMPARE(rebuilt.site, before.site);
    QCOMPARE(rebuilt.xhttp.mode, before.xhttp.mode);
    QCOMPARE(rebuilt.xhttp.host, before.xhttp.host);
    QCOMPARE(rebuilt.xhttp.path, before.xhttp.path);
    QCOMPARE(rebuilt.xhttp.xPadding.placement, before.xhttp.xPadding.placement);
    QCOMPARE(rebuilt.xhttp.xPadding.method, before.xhttp.xPadding.method);

    QVERIFY(rebuilt.xhttp.uplinkMethod.isEmpty());
    QVERIFY(rebuilt.xhttp.uplinkChunkSize.isEmpty());
    QVERIFY(rebuilt.xhttp.scMinPostsIntervalMsMin.isEmpty());
    QCOMPARE(rebuilt.xhttp.xmux.maxConcurrencyMin, QStringLiteral("0"));
}

void TestXrayServerInbound::realityIsDowngradedOnlyForMkcp_data()
{
    QTest::addColumn<QString>("transport");
    QTest::addColumn<QString>("security");
    QTest::addColumn<QString>("effective");

    QTest::newRow("mkcp + reality") << "mkcp" << "reality" << "none";
    QTest::newRow("mkcp + tls") << "mkcp" << "tls" << "tls";
    QTest::newRow("mkcp + none") << "mkcp" << "none" << "none";
    QTest::newRow("raw + reality") << "raw" << "reality" << "reality";
    QTest::newRow("xhttp + reality") << "xhttp" << "reality" << "reality";
}

void TestXrayServerInbound::realityIsDowngradedOnlyForMkcp()
{
    QFETCH(QString, transport);
    QFETCH(QString, security);
    QFETCH(QString, effective);

    XrayServerConfig c;
    c.transport = transport;
    c.security = security;

    QCOMPARE(xrayEffective::security(c), effective);
    QCOMPARE(c.security, security);
}

void TestXrayServerInbound::udp443FlowStaysOnTheDevice()
{
    XrayServerConfig c = fullyConfigured();
    c.transport = "raw";
    c.flow = "xtls-rprx-vision-udp443";

    QCOMPARE(xrayEffective::serverFlow(c), QStringLiteral("xtls-rprx-vision"));
    QCOMPARE(xrayEffective::clientFlow(c), QStringLiteral("xtls-rprx-vision-udp443"));

    XrayProtocolConfig cfg;
    cfg.serverConfig = c;
    XrayClientOutboundInputs inputs;
    inputs.serverAddress = "203.0.113.10";
    inputs.clientId = "11111111-2222-3333-4444-555555555555";
    inputs.realityPublicKey = "public-key";
    inputs.realityShortId = "shortid";
    const QString outbound = compact(cfg.toClientOutboundJson(inputs));
    QVERIFY2(outbound.contains(QStringLiteral("\"flow\":\"xtls-rprx-vision-udp443\"")), qPrintable(outbound));

    XrayServerConfig seeded = c;
    QCOMPARE(XrayServerConfig::fromServerInboundJson(c.toServerInboundJson(inboundInputs()), seeded),
             XrayServerJsonStatus::Ok);
    QCOMPARE(seeded.flow, QStringLiteral("xtls-rprx-vision-udp443"));
}

void TestXrayServerInbound::mkcpTlsOutboundHasNoFingerprint()
{
    XrayProtocolConfig cfg;
    cfg.serverConfig = fullyConfigured();
    cfg.serverConfig.transport = "mkcp";
    cfg.serverConfig.security = "tls";

    XrayClientOutboundInputs inputs;
    inputs.serverAddress = "203.0.113.10";
    inputs.clientId = "11111111-2222-3333-4444-555555555555";
    const QString outbound = compact(cfg.toClientOutboundJson(inputs));

    QVERIFY2(outbound.contains(QStringLiteral("\"tlsSettings\"")), qPrintable(outbound));
    QVERIFY2(!outbound.contains(QStringLiteral("\"fingerprint\"")), qPrintable(outbound));
}

void TestXrayServerInbound::xhttpPathGetsLeadingSlash()
{
    XrayServerConfig c = fullyConfigured();
    c.xhttp.path = "text";

    const QString inbound = compact(c.toServerInboundJson(inboundInputs()));
    QVERIFY2(inbound.contains(QStringLiteral("\"path\":\"/text\"")), qPrintable(inbound));
}

void TestXrayServerInbound::emptyRangeStaysCoreDefault()
{
    XrayServerConfig c = fullyConfigured();
    c.xhttp.scStreamUpServerSecsMin.clear();
    c.xhttp.scStreamUpServerSecsMax.clear();
    c.xhttp.scMaxEachPostBytesMin.clear();
    c.xhttp.scMaxEachPostBytesMax.clear();

    const QJsonObject inbound = c.toServerInboundJson(inboundInputs());
    const QString text = compact(inbound);
    QVERIFY2(!text.contains(QStringLiteral("scStreamUpServerSecs")), qPrintable(text));
    QVERIFY2(!text.contains(QStringLiteral("scMaxEachPostBytes")), qPrintable(text));

    XrayServerConfig rebuilt;
    QCOMPARE(XrayServerConfig::fromServerInboundJson(inbound, rebuilt), XrayServerJsonStatus::Ok);
    rebuilt.applyDefaults(false);
    QVERIFY(rebuilt.xhttp.scStreamUpServerSecsMin.isEmpty());
    QVERIFY(rebuilt.xhttp.scStreamUpServerSecsMax.isEmpty());
    QVERIFY(rebuilt.xhttp.scMaxEachPostBytesMin.isEmpty());
    QVERIFY(rebuilt.xhttp.scMaxEachPostBytesMax.isEmpty());
}

void TestXrayServerInbound::halfEmptyRangeUsesCoreDefault()
{
    XrayServerConfig c = fullyConfigured();
    c.xhttp.scStreamUpServerSecsMin.clear();
    c.xhttp.scStreamUpServerSecsMax = "50";

    const QString inbound = compact(c.toServerInboundJson(inboundInputs()));
    QVERIFY2(inbound.contains(QStringLiteral("\"scStreamUpServerSecs\":\"20-50\"")), qPrintable(inbound));
}

void TestXrayServerInbound::missingPaddingKeysUseCoreDefaults_data()
{
    QTest::addColumn<QJsonObject>("padding");
    QTest::addColumn<bool>("obfsMode");
    QTest::addColumn<QString>("placement");

    QTest::newRow("no keys") << QJsonObject {} << false << QString();
    QTest::newRow("only bytes") << QJsonObject { { "xPaddingBytes", "200-400" } } << false << QString();
    QTest::newRow("only key") << QJsonObject { { "xPaddingKey", "x_pad" } } << false << QString();
    QTest::newRow("only obfs mode") << QJsonObject { { "xPaddingObfsMode", true } } << true << "queryInHeader";
    QTest::newRow("obfs mode with placement")
            << QJsonObject { { "xPaddingObfsMode", true }, { "xPaddingPlacement", "cookie" } } << true << "cookie";
}

void TestXrayServerInbound::missingPaddingKeysUseCoreDefaults()
{
    QFETCH(QJsonObject, padding);
    QFETCH(bool, obfsMode);
    QFETCH(QString, placement);

    QJsonObject config {
        { "inbounds", QJsonArray { xrayInbound::parse(xrayInbound::templateFromServerConfig(fullyConfigured())) } }
    };
    xraytest::editSection(config, "inbounds", "xhttpSettings", [&padding](QJsonObject &xhttp) {
        for (const QString &key : xhttp.keys()) {
            if (key.startsWith("xPadding"))
                xhttp.remove(key);
        }
        for (auto it = padding.begin(); it != padding.end(); ++it)
            xhttp[it.key()] = it.value();
    });

    XrayServerConfig srv;
    QVERIFY(xrayInbound::applyTemplate(xrayInbound::format(xrayInbound::inboundFromServerJson(config)), srv));

    const QJsonObject client = xraytest::clientJson(srv).value("outbounds").toArray().first().toObject();
    const QJsonObject xhttp = client.value("streamSettings").toObject().value("xhttpSettings").toObject();
    QVERIFY(!xhttp.isEmpty());
    QCOMPARE(xhttp.value("xPaddingObfsMode").toBool(), obfsMode);
    QCOMPARE(xhttp.value("xPaddingPlacement").toString(), placement);
}

QTEST_APPLESS_MAIN(TestXrayServerInbound)

#include "testXrayServerInbound.moc"
