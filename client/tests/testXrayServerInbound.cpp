#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

#include "core/models/protocols/xrayProtocolConfig.h"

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
    void rebuildFromServerLosesOnlyDeviceSettings();
    void realityIsDowngradedOnlyForMkcp_data();
    void realityIsDowngradedOnlyForMkcp();
    void refreshClientFromRemoteInbound();
    void rejectUnsupportedRemoteInbound();
    void udp443FlowStaysOnTheDevice();
    void mkcpTlsOutboundHasNoFingerprint();
    void xhttpPathGetsLeadingSlash();
    void updatePreservesCustomRouting();
    void updatePreservesExtraRealitySettings();
    void switchingTransportRemovesInactiveSettings();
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

void TestXrayServerInbound::refreshClientFromRemoteInbound()
{
    auto server = fullyConfigured().toServerInboundJson(inboundInputs());
    auto inbound = server.value("inbounds").toArray().first().toObject();
    inbound["port"] = "8443";
    server["inbounds"] = QJsonArray { inbound };

    XrayProtocolConfig cached;
    cached.serverConfig.port = "443";
    cached.serverConfig.transport = "raw";
    cached.serverConfig.security = "none";
    cached.serverConfig.fingerprint = "safari";
    QCOMPARE(XrayServerConfig::fromServerInboundJson(server, cached.serverConfig), XrayServerJsonStatus::Ok);

    const auto outbound = cached.toClientOutboundJson({}).value("outbounds").toArray().first().toObject();
    const auto peer = outbound.value("settings").toObject().value("vnext").toArray().first().toObject();
    QCOMPARE(peer.value("port").toInt(), 8443);
    const auto stream = outbound.value("streamSettings").toObject();
    QCOMPARE(stream.value("network").toString(), QStringLiteral("xhttp"));
    QCOMPARE(stream.value("security").toString(), QStringLiteral("reality"));
    const auto reality = stream.value("realitySettings").toObject();
    QCOMPARE(reality.value("serverName").toString(), QStringLiteral("sni.example.com"));
    QCOMPARE(reality.value("fingerprint").toString(), QStringLiteral("safari"));
}

void TestXrayServerInbound::rejectUnsupportedRemoteInbound()
{
    auto server = fullyConfigured().toServerInboundJson(inboundInputs());
    const auto original = server.value("inbounds").toArray().first().toObject();
    auto socks = original;
    socks["protocol"] = "socks";
    auto zeroPort = original;
    zeroPort["port"] = 0;
    auto overflow = original;
    overflow["port"] = "65536";
    XrayServerConfig cached;
    cached.port = "443";
    for (const auto &entry : { socks, zeroPort, overflow }) {
        server["inbounds"] = QJsonArray { entry };
        QVERIFY(XrayServerConfig::fromServerInboundJson(server, cached) != XrayServerJsonStatus::Ok);
        QCOMPARE(cached.port, QStringLiteral("443"));
    }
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

void TestXrayServerInbound::updatePreservesCustomRouting()
{
    auto inputs = inboundInputs();
    auto config = fullyConfigured();
    auto server = config.toServerInboundJson(inputs);
    server["routing"] = QJsonObject { { "domainStrategy", "AsIs" } };
    auto outbounds = server.value("outbounds").toArray();
    outbounds.append(QJsonObject { { "protocol", "blackhole" }, { "tag", "drop" } });
    server["outbounds"] = outbounds;
    auto inbounds = server.value("inbounds").toArray();
    inbounds.append(QJsonObject { { "tag", "second" } });
    server["inbounds"] = inbounds;
    inputs.existingServer = server;
    config.site = "changed.example.com";
    const auto updated = config.toServerInboundJson(inputs);
    QCOMPARE(updated.value("outbounds").toArray(), outbounds);
    QCOMPARE(updated.value("routing"), server.value("routing"));
    QCOMPARE(updated.value("inbounds").toArray().last(), inbounds.last());
    QCOMPARE(XrayServerConfig::clientsFromServerInboundJson(updated), inputs.clients);
    QVERIFY(compact(updated).contains("changed.example.com"));
    QVERIFY(compact(updated).contains("private-key"));
    QVERIFY(compact(updated).contains("shortid"));
}

void TestXrayServerInbound::updatePreservesExtraRealitySettings()
{
    auto inputs = inboundInputs();
    auto config = fullyConfigured();
    auto server = config.toServerInboundJson(inputs);
    auto inbound = server.value("inbounds").toArray().first().toObject();
    auto stream = inbound.value("streamSettings").toObject();
    auto reality = stream.value("realitySettings").toObject();
    reality["maxTimeDiff"] = 120000;
    reality["serverNames"] = QJsonArray { config.sni, "extra.example.com" };
    reality["shortIds"] = QJsonArray { "abcd", inputs.realityShortId };
    stream["realitySettings"] = reality;
    inbound["streamSettings"] = stream;
    server["inbounds"] = QJsonArray { inbound };

    config.site = "changed.example.com";
    config.sni = "new.example.com";
    reality["dest"] = "changed.example.com:443";
    reality["serverNames"] = QJsonArray { config.sni, "extra.example.com" };
    inputs.existingServer = server;
    const auto updated = config.toServerInboundJson(inputs);
    const auto first = updated.value("inbounds").toArray().first().toObject();
    QCOMPARE(first.value("streamSettings").toObject().value("realitySettings").toObject(), reality);

    inputs.existingServer = updated;
    QCOMPARE(config.toServerInboundJson(inputs), updated);
}

void TestXrayServerInbound::switchingTransportRemovesInactiveSettings()
{
    auto inputs = inboundInputs();
    auto config = fullyConfigured();
    inputs.existingServer = config.toServerInboundJson(inputs);
    config.transport = "raw";
    config.security = "tls";
    const auto updated = config.toServerInboundJson(inputs);
    const auto first = updated.value("inbounds").toArray().first().toObject();
    const auto stream = first.value("streamSettings").toObject();
    QVERIFY(stream.contains("tlsSettings"));
    QVERIFY(!stream.contains("realitySettings"));
    QVERIFY(!stream.contains("xhttpSettings"));
}

QTEST_APPLESS_MAIN(TestXrayServerInbound)

#include "testXrayServerInbound.moc"
