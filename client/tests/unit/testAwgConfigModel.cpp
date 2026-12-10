#include <QSignalSpy>
#include <QTest>

#include "core/utils/constants/protocolConstants.h"
#include "ui/models/protocols/awgConfigModel.h"

using namespace amnezia;

class TestAwgConfigModel : public QObject
{
    Q_OBJECT

private:
    AwgConfigModel m_model;

    static AwgProtocolConfig createConfig(const QString &version = protocols::awg::awgV3)
    {
        AwgProtocolConfig config { };

        AwgServerConfig server;
        server.port = "51820";
        server.subnetAddress = "10.8.0.1";
        server.subnetCidr = "24";
        server.protocolVersion = version;
        server.junkPacketCount = "4";
        server.junkPacketMinSize = "10";
        server.junkPacketMaxSize = "50";
        server.initPacketJunkSize = "40";
        server.responsePacketJunkSize = "40";
        server.cookieReplyPacketJunkSize = "40";
        server.transportPacketJunkSize = "40";
        server.initPacketMagicHeader = "12345678";
        server.responsePacketMagicHeader = "87654321";
        server.underloadPacketMagicHeader = "11111111";
        server.transportPacketMagicHeader = "22222222";
        server.specialJunk1 = "1";
        server.specialJunk2 = "2";
        server.specialJunk3 = "3";
        server.specialJunk4 = "4";
        server.specialJunk5 = "5";
        server.headerProtectionKey = "server_header_key";
        server.contentPaddingAddition = "16";
        server.rekeyAfterTime = "120";
        server.rekeyTimeout = "10";
        server.rejectAfterTime = "180";
        server.keepaliveTimeout = "10";
        server.maxHandshakeAttempts = "5";
        server.randomTrailers = protocols::awg::awgBoolOn;
        server.disableCookies = { };

        config.serverConfig = server;

        AwgClientConfig client { };
        client.hostName = "example.com";
        client.port = 51820;
        client.clientIp = "10.8.0.2";
        client.clientPrivateKey = "client_private_key";
        client.clientPublicKey = "client_public_key";
        client.serverPublicKey = "server_public_key";
        client.presharedKey = "preshared_key";
        client.mtu = "1280";
        client.junkPacketCount = "4";
        client.junkPacketMinSize = "10";
        client.junkPacketMaxSize = "50";
        client.specialJunk1 = "1";
        client.specialJunk2 = "2";
        client.specialJunk3 = "3";
        client.specialJunk4 = "4";
        client.specialJunk5 = "5";
        client.headerProtectionKey = "client_header_key";
        client.contentPaddingAddition = "16";
        client.rekeyAfterTime = "120";
        client.rekeyTimeout = "10";
        client.rejectAfterTime = "180";
        client.keepaliveTimeout = "10";
        client.maxHandshakeAttempts = "5";
        client.randomTrailers = protocols::awg::awgBoolOn;
        client.disableCookies = { };

        config.clientConfig = client;

        return config;
    }

private slots:

    void init()
    {
        m_model.updateModel(DockerContainer::Awg2, createConfig());
    }

    void updateModelEmitsChanged()
    {
        AwgConfigModel model;

        QSignalSpy spy(&model, &AwgConfigModel::changed);
        QVERIFY(spy.isValid());

        model.updateModel(DockerContainer::Awg2, createConfig());

        QCOMPARE(spy.count(), 1);
    }

    void serverPropertiesAreInitialized()
    {
        QCOMPARE(m_model.subnetAddress(), QString("10.8.0.1"));
        QCOMPARE(m_model.port(), QString("51820"));

        QCOMPARE(m_model.serverJunkPacketCount(), QString("4"));
        QCOMPARE(m_model.serverJunkPacketMinSize(), QString("10"));
        QCOMPARE(m_model.serverJunkPacketMaxSize(), QString("50"));

        QCOMPARE(m_model.serverInitPacketJunkSize(), QString("40"));
        QCOMPARE(m_model.serverResponsePacketJunkSize(), QString("40"));
        QCOMPARE(m_model.serverCookieReplyPacketJunkSize(), QString("40"));
        QCOMPARE(m_model.serverTransportPacketJunkSize(), QString("40"));

        QCOMPARE(m_model.serverInitPacketMagicHeader(), QString("12345678"));
        QCOMPARE(m_model.serverResponsePacketMagicHeader(), QString("87654321"));
        QCOMPARE(m_model.serverUnderloadPacketMagicHeader(), QString("11111111"));
        QCOMPARE(m_model.serverTransportPacketMagicHeader(), QString("22222222"));

        QCOMPARE(m_model.serverSpecialJunk1(), QString("1"));
        QCOMPARE(m_model.serverSpecialJunk2(), QString("2"));
        QCOMPARE(m_model.serverSpecialJunk3(), QString("3"));
        QCOMPARE(m_model.serverSpecialJunk4(), QString("4"));
        QCOMPARE(m_model.serverSpecialJunk5(), QString("5"));

        QCOMPARE(m_model.serverContentPaddingAddition(), QString("16"));
        QCOMPARE(m_model.serverRekeyAfterTime(), QString("120"));
        QCOMPARE(m_model.serverRekeyTimeout(), QString("10"));
        QCOMPARE(m_model.serverRejectAfterTime(), QString("180"));
        QCOMPARE(m_model.serverKeepaliveTimeout(), QString("10"));
        QCOMPARE(m_model.serverMaxHandshakeAttempts(), QString("5"));
    }

    void clientPropertiesAreInitialized()
    {
        QCOMPARE(m_model.clientHostName(), QString("example.com"));
        QCOMPARE(m_model.clientPort(), QString("51820"));
        QCOMPARE(m_model.clientMtu(), QString("1280"));

        QCOMPARE(m_model.clientJunkPacketCount(), QString("4"));
        QCOMPARE(m_model.clientJunkPacketMinSize(), QString("10"));
        QCOMPARE(m_model.clientJunkPacketMaxSize(), QString("50"));

        QCOMPARE(m_model.clientSpecialJunk1(), QString("1"));
        QCOMPARE(m_model.clientSpecialJunk2(), QString("2"));
        QCOMPARE(m_model.clientSpecialJunk3(), QString("3"));
        QCOMPARE(m_model.clientSpecialJunk4(), QString("4"));
        QCOMPARE(m_model.clientSpecialJunk5(), QString("5"));

        QCOMPARE(m_model.clientContentPaddingAddition(), QString("16"));
        QCOMPARE(m_model.clientRekeyAfterTime(), QString("120"));
        QCOMPARE(m_model.clientRekeyTimeout(), QString("10"));
        QCOMPARE(m_model.clientRejectAfterTime(), QString("180"));
        QCOMPARE(m_model.clientKeepaliveTimeout(), QString("10"));
        QCOMPARE(m_model.clientMaxHandshakeAttempts(), QString("5"));
    }

    void settersUpdateServerProperties()
    {
        QSignalSpy spy(&m_model, &AwgConfigModel::changed);
        QVERIFY(spy.isValid());

        m_model.setSubnetAddress("10.9.0.1");
        QCOMPARE(m_model.subnetAddress(), QString("10.9.0.1"));

        m_model.setPort("51821");
        QCOMPARE(m_model.port(), QString("51821"));

        m_model.setServerJunkPacketCount("5");
        QCOMPARE(m_model.serverJunkPacketCount(), QString("5"));

        m_model.setServerJunkPacketMinSize("11");
        QCOMPARE(m_model.serverJunkPacketMinSize(), QString("11"));

        m_model.setServerJunkPacketMaxSize("51");
        QCOMPARE(m_model.serverJunkPacketMaxSize(), QString("51"));

        m_model.setServerInitPacketJunkSize("41");
        QCOMPARE(m_model.serverInitPacketJunkSize(), QString("41"));

        m_model.setServerResponsePacketJunkSize("42");
        QCOMPARE(m_model.serverResponsePacketJunkSize(), QString("42"));

        m_model.setServerCookieReplyPacketJunkSize("43");
        QCOMPARE(m_model.serverCookieReplyPacketJunkSize(), QString("43"));

        m_model.setServerTransportPacketJunkSize("44");
        QCOMPARE(m_model.serverTransportPacketJunkSize(), QString("44"));

        m_model.setServerInitPacketMagicHeader("33333333");
        QCOMPARE(m_model.serverInitPacketMagicHeader(), QString("33333333"));

        m_model.setServerResponsePacketMagicHeader("44444444");
        QCOMPARE(m_model.serverResponsePacketMagicHeader(), QString("44444444"));

        m_model.setServerUnderloadPacketMagicHeader("55555555");
        QCOMPARE(m_model.serverUnderloadPacketMagicHeader(), QString("55555555"));

        m_model.setServerTransportPacketMagicHeader("66666666");
        QCOMPARE(m_model.serverTransportPacketMagicHeader(), QString("66666666"));

        m_model.setServerSpecialJunk1("91");
        QCOMPARE(m_model.serverSpecialJunk1(), QString("91"));

        m_model.setServerSpecialJunk2("92");
        QCOMPARE(m_model.serverSpecialJunk2(), QString("92"));

        m_model.setServerSpecialJunk3("93");
        QCOMPARE(m_model.serverSpecialJunk3(), QString("93"));

        m_model.setServerSpecialJunk4("94");
        QCOMPARE(m_model.serverSpecialJunk4(), QString("94"));

        m_model.setServerSpecialJunk5("95");
        QCOMPARE(m_model.serverSpecialJunk5(), QString("95"));

        m_model.setServerContentPaddingAddition("32");
        QCOMPARE(m_model.serverContentPaddingAddition(), QString("32"));

        m_model.setServerRekeyAfterTime("300");
        QCOMPARE(m_model.serverRekeyAfterTime(), QString("300"));

        m_model.setServerRekeyTimeout("20");
        QCOMPARE(m_model.serverRekeyTimeout(), QString("20"));

        m_model.setServerRejectAfterTime("360");
        QCOMPARE(m_model.serverRejectAfterTime(), QString("360"));

        m_model.setServerKeepaliveTimeout("30");
        QCOMPARE(m_model.serverKeepaliveTimeout(), QString("30"));

        m_model.setServerMaxHandshakeAttempts("10");
        QCOMPARE(m_model.serverMaxHandshakeAttempts(), QString("10"));

        QCOMPARE(spy.count(), 24);
    }

    void settersUpdateClientProperties()
    {
        QSignalSpy spy(&m_model, &AwgConfigModel::changed);
        QVERIFY(spy.isValid());

        m_model.setClientCascadeEndpoint("client.example.com");
        QCOMPARE(m_model.clientCascadeEndpoint(), QString("client.example.com"));

        m_model.setClientCascadePort("8443");
        QCOMPARE(m_model.clientCascadePort(), QString("8443"));

        m_model.setClientMtu("1420");
        QCOMPARE(m_model.clientMtu(), QString("1420"));

        m_model.setClientJunkPacketCount("6");
        QCOMPARE(m_model.clientJunkPacketCount(), QString("6"));

        m_model.setClientJunkPacketMinSize("11");
        QCOMPARE(m_model.clientJunkPacketMinSize(), QString("11"));

        m_model.setClientJunkPacketMaxSize("51");
        QCOMPARE(m_model.clientJunkPacketMaxSize(), QString("51"));

        m_model.setClientSpecialJunk1("91");
        QCOMPARE(m_model.clientSpecialJunk1(), QString("91"));

        m_model.setClientSpecialJunk2("92");
        QCOMPARE(m_model.clientSpecialJunk2(), QString("92"));

        m_model.setClientSpecialJunk3("93");
        QCOMPARE(m_model.clientSpecialJunk3(), QString("93"));

        m_model.setClientSpecialJunk4("94");
        QCOMPARE(m_model.clientSpecialJunk4(), QString("94"));

        m_model.setClientSpecialJunk5("95");
        QCOMPARE(m_model.clientSpecialJunk5(), QString("95"));

        m_model.setClientContentPaddingAddition("32");
        QCOMPARE(m_model.clientContentPaddingAddition(), QString("32"));

        m_model.setClientRekeyAfterTime("300");
        QCOMPARE(m_model.clientRekeyAfterTime(), QString("300"));

        m_model.setClientRekeyTimeout("20");
        QCOMPARE(m_model.clientRekeyTimeout(), QString("20"));

        m_model.setClientRejectAfterTime("360");
        QCOMPARE(m_model.clientRejectAfterTime(), QString("360"));

        m_model.setClientKeepaliveTimeout("30");
        QCOMPARE(m_model.clientKeepaliveTimeout(), QString("30"));

        m_model.setClientMaxHandshakeAttempts("10");
        QCOMPARE(m_model.clientMaxHandshakeAttempts(), QString("10"));

        QCOMPARE(spy.count(), 17);
    }

    void settersUpdateCascadeProperties()
    {
        QSignalSpy spy(&m_model, &AwgConfigModel::changed);
        QVERIFY(spy.isValid());

        m_model.setCascadeEndpoint("cascade.example.com");
        QCOMPARE(m_model.cascadeEndpoint(), QString("cascade.example.com"));

        m_model.setCascadePort("443");
        QCOMPARE(m_model.cascadePort(), QString("443"));

        QCOMPARE(spy.count(), 2);
    }

    void settingSameValueDoesNotEmitChanged()
    {
        QSignalSpy spy(&m_model, &AwgConfigModel::changed);
        QVERIFY(spy.isValid());

        m_model.setSubnetAddress(m_model.subnetAddress());
        m_model.setPort(m_model.port());
        m_model.setClientMtu(m_model.clientMtu());
        m_model.setClientJunkPacketCount(m_model.clientJunkPacketCount());

        QCOMPARE(spy.count(), 0);
    }

    void clientBooleanProperties()
    {
        QVERIFY(m_model.clientHeaderProtectionEnabled());
        QVERIFY(m_model.clientRandomTrailers());
        QVERIFY(!m_model.clientDisableCookies());

        QSignalSpy spy(&m_model, &AwgConfigModel::changed);
        QVERIFY(spy.isValid());

        m_model.setClientRandomTrailers(false);
        QVERIFY(!m_model.clientRandomTrailers());

        m_model.setClientRandomTrailers(true);
        QVERIFY(m_model.clientRandomTrailers());

        m_model.setClientDisableCookies(true);
        QVERIFY(m_model.clientDisableCookies());

        m_model.setClientDisableCookies(false);
        QVERIFY(!m_model.clientDisableCookies());

        QCOMPARE(spy.count(), 4);
    }

    void serverBooleanProperties()
    {
        QVERIFY(m_model.serverHeaderProtectionEnabled());
        QVERIFY(m_model.serverRandomTrailers());
        QVERIFY(!m_model.serverDisableCookies());

        QSignalSpy spy(&m_model, &AwgConfigModel::changed);
        QVERIFY(spy.isValid());

        m_model.setServerRandomTrailers(false);
        QVERIFY(!m_model.serverRandomTrailers());

        m_model.setServerRandomTrailers(true);
        QVERIFY(m_model.serverRandomTrailers());

        m_model.setServerDisableCookies(true);
        QVERIFY(m_model.serverDisableCookies());

        m_model.setServerDisableCookies(false);
        QVERIFY(!m_model.serverDisableCookies());

        QCOMPARE(spy.count(), 4);
    }

    void headerProtectionCanBeDisabledAndEnabled()
    {
        QSignalSpy spy(&m_model, &AwgConfigModel::changed);
        QVERIFY(spy.isValid());

        m_model.setServerHeaderProtectionEnabled(false);
        QVERIFY(!m_model.serverHeaderProtectionEnabled());

        m_model.setServerHeaderProtectionEnabled(true);
        QVERIFY(m_model.serverHeaderProtectionEnabled());

        QCOMPARE(spy.count(), 2);
    }

    void defaultValuesAreApplied()
    {
        AwgProtocolConfig config { };

        m_model.updateModel(DockerContainer::Awg2, config);

        QCOMPARE(m_model.subnetAddress(), protocols::wireguard::defaultSubnetAddress);
        QCOMPARE(m_model.clientMtu(), protocols::awg::defaultMtu);
    }

    void missingClientConfigIsInitialized()
    {
        AwgProtocolConfig config { };
        config.serverConfig.protocolVersion = protocols::awg::awgV3;

        QVERIFY(!config.clientConfig.has_value());

        m_model.updateModel(DockerContainer::Awg2, config);

        const AwgProtocolConfig result = m_model.getProtocolConfig();

        QVERIFY(result.clientConfig.has_value());
        QCOMPARE(m_model.clientMtu(), protocols::awg::defaultMtu);
    }

    void awgVersionDetection()
    {
        m_model.updateModel(DockerContainer::Awg2, createConfig(protocols::awg::awgV2));

        QVERIFY(m_model.isAwg2());
        QVERIFY(!m_model.isAwg3());

        m_model.updateModel(DockerContainer::Awg2, createConfig(protocols::awg::awgV3));

        QVERIFY(m_model.isAwg2());
        QVERIFY(m_model.isAwg3());

        m_model.updateModel(DockerContainer::Awg2, createConfig("unknown"));

        QVERIFY(!m_model.isAwg2());
        QVERIFY(!m_model.isAwg3());
    }

    void serverSettingsEquality()
    {
        QVERIFY(m_model.isServerSettingsEqual());

        m_model.setPort("51821");

        QVERIFY(!m_model.isServerSettingsEqual());
    }

    void getProtocolConfigPreservesUnchangedClientConfig()
    {
        const AwgProtocolConfig result = m_model.getProtocolConfig();

        QVERIFY(result.clientConfig.has_value());

        QCOMPARE(result.clientConfig->hostName, QString("example.com"));
        QCOMPARE(result.clientConfig->mtu, QString("1280"));
    }

    void getProtocolConfigClearsClientConfigAfterServerChange()
    {
        m_model.setPort("51821");

        const AwgProtocolConfig result = m_model.getProtocolConfig();

        QVERIFY(!result.clientConfig.has_value());
    }

    void getProtocolConfigSynchronizesCascadeSettings()
    {
        m_model.setCascadeEndpoint("cascade.example.com");
        m_model.setCascadePort("443");

        const AwgProtocolConfig result = m_model.getProtocolConfig();

        QVERIFY(result.clientConfig.has_value());

        QCOMPARE(result.clientConfig->cascadeEndpoint, QString("cascade.example.com"));
        QCOMPARE(result.clientConfig->cascadePort, QString("443"));
    }

    void clientCascadeSettings()
    {
        m_model.setClientCascadeEndpoint("client.example.com");
        m_model.setClientCascadePort("8443");

        QCOMPARE(m_model.clientCascadeEndpoint(), QString("client.example.com"));
        QCOMPARE(m_model.clientCascadePort(), QString("8443"));
    }

    void clientPortReturnsEmptyWhenPortIsNotPositive()
    {
        AwgProtocolConfig config = createConfig();
        config.clientConfig->port = 0;

        m_model.updateModel(DockerContainer::Awg2, config);

        QCOMPARE(m_model.clientPort(), QString());
    }

    void toggleValuesAreCaseInsensitive()
    {
        AwgProtocolConfig config = createConfig();

        config.clientConfig->randomTrailers = "ON";
        config.clientConfig->disableCookies = "on";

        config.serverConfig.randomTrailers = "ON";
        config.serverConfig.disableCookies = "on";

        m_model.updateModel(DockerContainer::Awg2, config);

        QVERIFY(m_model.clientRandomTrailers());
        QVERIFY(m_model.clientDisableCookies());
        QVERIFY(m_model.serverRandomTrailers());
        QVERIFY(m_model.serverDisableCookies());
    }

    void isHeadersEqual()
    {
        QVERIFY(m_model.isHeadersEqual("111", "222", "333", "333"));
        QVERIFY(!m_model.isHeadersEqual("111", "222", "333", "444"));
        QVERIFY(!m_model.isHeadersEqual("", "", "", ""));
    }

    void isPacketSizeEqual()
    {
        QVERIFY(m_model.isPacketSizeEqual(0, 56, 84, 116));
        QVERIFY(!m_model.isPacketSizeEqual(0, 0, 0, 0));
    }
};

QTEST_MAIN(TestAwgConfigModel)
#include "testAwgConfigModel.moc"
