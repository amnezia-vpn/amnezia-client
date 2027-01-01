#include <QSignalSpy>
#include <QTest>

#include "core/utils/constants/protocolConstants.h"
#include "ui/models/protocols/wireguardConfigModel.h"

using namespace amnezia;

class TestWireGuardConfigModel : public QObject
{
    Q_OBJECT

private:
    WireGuardConfigModel m_model;

    static WireGuardProtocolConfig createConfig()
    {
        WireGuardProtocolConfig config;

        WireGuardServerConfig server;
        server.port = "51820";
        server.subnetAddress = "10.8.1.0";
        server.subnetMask = "255.255.255.0";
        server.subnetCidr = "24";
        server.cascadeEndpoint = "server-cascade.example.com";
        server.cascadePort = "51821";
        config.serverConfig = server;

        WireGuardClientConfig client { };
        client.nativeConfig = "[Interface]\n"
                              "PrivateKey = private-key\n"
                              "Address = 10.8.1.2/32\n"
                              "\n"
                              "[Peer]\n"
                              "PublicKey = public-key\n"
                              "Endpoint = server.example.com:51820\n";
        client.hostName = "server.example.com";
        client.port = 51820;
        client.cascadeEndpoint = "server-cascade.example.com";
        client.cascadePort = "51821";
        client.clientIp = "10.8.1.2";
        client.clientPrivateKey = "private-key";
        client.clientPublicKey = "client-public-key";
        client.serverPublicKey = "server-public-key";
        client.presharedKey = "preshared-key";
        client.clientId = "client-id";
        client.allowedIps = { "0.0.0.0/0", "::/0" };
        client.persistentKeepAlive = "25";
        client.mtu = "1280";

        config.clientConfig = client;

        return config;
    }

private slots:
    void init()
    {
        m_model.updateModel(DockerContainer::WireGuard, createConfig());
    }

    void updateModelEmitsChanged()
    {
        WireGuardConfigModel model;

        QSignalSpy spy(&model, &WireGuardConfigModel::changed);
        QVERIFY(spy.isValid());

        model.updateModel(DockerContainer::WireGuard, createConfig());

        QCOMPARE(spy.count(), 1);
    }

    void serverPropertiesAreInitialized()
    {
        QCOMPARE(m_model.subnetAddress(), QString("10.8.1.0"));
        QCOMPARE(m_model.port(), QString("51820"));
        QCOMPARE(m_model.cascadeEndpoint(), QString("server-cascade.example.com"));
        QCOMPARE(m_model.cascadePort(), QString("51821"));
    }

    void clientPropertiesAreInitialized()
    {
        QCOMPARE(m_model.clientHostName(), QString("server.example.com"));
        QCOMPARE(m_model.clientPort(), QString("51820"));
        QCOMPARE(m_model.clientCascadeEndpoint(), QString("server-cascade.example.com"));
        QCOMPARE(m_model.clientCascadePort(), QString("51821"));
        QCOMPARE(m_model.clientMtu(), QString("1280"));
    }

    void serverSettersUpdateValuesAndEmitChanged()
    {
        QSignalSpy spy(&m_model, &WireGuardConfigModel::changed);
        QVERIFY(spy.isValid());

        m_model.setSubnetAddress("10.9.0.0");
        QCOMPARE(m_model.subnetAddress(), QString("10.9.0.0"));

        m_model.setPort("51830");
        QCOMPARE(m_model.port(), QString("51830"));

        m_model.setCascadeEndpoint("cascade.example.com");
        QCOMPARE(m_model.cascadeEndpoint(), QString("cascade.example.com"));

        m_model.setCascadePort("51831");
        QCOMPARE(m_model.cascadePort(), QString("51831"));

        QCOMPARE(spy.count(), 4);
    }

    void settingSameServerValueDoesNotEmitChanged()
    {
        QSignalSpy spy(&m_model, &WireGuardConfigModel::changed);
        QVERIFY(spy.isValid());

        m_model.setSubnetAddress("10.8.1.0");
        m_model.setPort("51820");
        m_model.setCascadeEndpoint("server-cascade.example.com");
        m_model.setCascadePort("51821");

        QCOMPARE(spy.count(), 0);
    }

    void clientSettersUpdateValuesAndEmitChanged()
    {
        QSignalSpy spy(&m_model, &WireGuardConfigModel::changed);
        QVERIFY(spy.isValid());

        m_model.setClientCascadeEndpoint("client-cascade.example.com");
        QCOMPARE(m_model.clientCascadeEndpoint(), QString("client-cascade.example.com"));

        m_model.setClientCascadePort("51840");
        QCOMPARE(m_model.clientCascadePort(), QString("51840"));

        m_model.setClientMtu("1380");
        QCOMPARE(m_model.clientMtu(), QString("1380"));

        QCOMPARE(spy.count(), 3);
    }

    void settingSameClientValueDoesNotEmitChanged()
    {
        QSignalSpy spy(&m_model, &WireGuardConfigModel::changed);
        QVERIFY(spy.isValid());

        m_model.setClientCascadeEndpoint("server-cascade.example.com");
        m_model.setClientCascadePort("51821");
        m_model.setClientMtu("1280");

        QCOMPARE(spy.count(), 0);
    }

    void defaultValuesAreApplied()
    {
        WireGuardConfigModel model;
        WireGuardProtocolConfig config;

        model.updateModel(DockerContainer::WireGuard, config);

        QCOMPARE(model.subnetAddress(), QString(protocols::wireguard::defaultSubnetAddress));
        QCOMPARE(model.clientMtu(), QString(protocols::wireguard::defaultMtu));
    }

    void missingClientConfigIsCreated()
    {
        WireGuardConfigModel model;
        WireGuardProtocolConfig config = createConfig();
        config.clearClientConfig();

        model.updateModel(DockerContainer::WireGuard, config);

        QCOMPARE(model.clientMtu(), QString(protocols::wireguard::defaultMtu));
        QVERIFY(model.clientHostName().isEmpty());
        QVERIFY(model.clientPort().isEmpty());
    }

    void clientMtuCanBeSetWithoutExistingClientConfig()
    {
        WireGuardConfigModel model;
        WireGuardProtocolConfig config;
        config.clearClientConfig();

        model.updateModel(DockerContainer::WireGuard, config);

        model.setClientMtu("1420");

        QCOMPARE(model.clientMtu(), QString("1420"));
    }

    void serverSettingsEquality()
    {
        QVERIFY(m_model.isServerSettingsEqual());

        m_model.setCascadeEndpoint("new-cascade.example.com");

        QVERIFY(m_model.isServerSettingsEqual());

        m_model.setPort("51830");

        QVERIFY(!m_model.isServerSettingsEqual());
    }

    void changingServerPortClearsClientConfig()
    {
        m_model.setPort("51830");

        const WireGuardProtocolConfig result = m_model.getProtocolConfig();

        QVERIFY(!result.hasClientConfig());
    }

    void changingServerSubnetClearsClientConfig()
    {
        m_model.setSubnetAddress("10.10.0.0");

        const WireGuardProtocolConfig result = m_model.getProtocolConfig();

        QVERIFY(!result.hasClientConfig());
    }

    void changingCascadeSettingsUpdatesClientConfig()
    {
        m_model.setCascadeEndpoint("new-cascade.example.com");
        m_model.setCascadePort("51850");

        const WireGuardProtocolConfig result = m_model.getProtocolConfig();

        QVERIFY(result.hasClientConfig());
        QCOMPARE(result.clientConfig->cascadeEndpoint, QString("new-cascade.example.com"));
        QCOMPARE(result.clientConfig->cascadePort, QString("51850"));
    }

    void changingOnlyClientSettingsPreservesServerConfig()
    {
        m_model.setClientMtu("1400");

        const WireGuardProtocolConfig result = m_model.getProtocolConfig();

        QVERIFY(result.hasClientConfig());
        QCOMPARE(result.clientConfig->mtu, QString("1400"));
        QCOMPARE(result.serverConfig.port, QString("51820"));
        QCOMPARE(result.serverConfig.subnetAddress, QString("10.8.1.0"));
    }

    void clientPortReturnsEmptyWhenPortIsZero()
    {
        WireGuardProtocolConfig config = createConfig();
        config.clientConfig->port = 0;

        WireGuardConfigModel model;
        model.updateModel(DockerContainer::WireGuard, config);

        QVERIFY(model.clientPort().isEmpty());
    }
};

QTEST_MAIN(TestWireGuardConfigModel)
#include "testWireGuardConfigModel.moc"
