#include <QRegularExpression>
#include <QSignalSpy>
#include <QtTest/QtTest>

#include "core/utils/constants/configKeys.h"
#include "core/utils/constants/protocolConstants.h"
#include "ui/models/services/tProxyConfigModel.h"

using namespace amnezia;

class TestTProxyConfigModel : public QObject
{
    Q_OBJECT

private slots:
    void initialState();
    void defaultValues();

    void setPort();
    void setHttpPort();
    void setSecret();
    void validateAndSetSecret();
    void generateSecret();
    void setHostname();
    void setAcmeEmail();
    void setCarrierMode();
    void setWorkers();
    void setEnabled();

    void updateModelFromProtocolConfig();
    void updateModelFromJson();
    void updateModelAppliesDefaults();
    void getProtocolConfig();
    void getConfig();

    void validateHostname();
    void hostnameTypingIncomplete();
    void sanitizeHostname();

    void validateAcmeEmail();
    void acmeEmailTypingIncomplete();
    void sanitizeAcmeEmail();

    void validateCarrierMode();
    void carrierModeLabel();

    void sanitizeWorkers();
    void sanitizePort();
};

void TestTProxyConfigModel::initialState()
{
    TProxyConfigModel model;

    QCOMPARE(model.getPort(), model.defaultPort());
    QCOMPARE(model.getHttpPort(), model.defaultHttpPort());
    QCOMPARE(model.getSecret(), QString());
    QCOMPARE(model.getHostname(), QString());
    QCOMPARE(model.getAcmeEmail(), QString());
    QCOMPARE(model.getCarrierMode(), model.carrierModeHttps());
    QCOMPARE(model.getWorkers(), model.defaultWorkers());
    QCOMPARE(model.isEnabled(), true);
    QCOMPARE(model.tgLink(), QString());
    QCOMPARE(model.tmeLink(), QString());
}

void TestTProxyConfigModel::defaultValues()
{
    TProxyConfigModel model;

    QCOMPARE(model.defaultPort(), QString(protocols::tProxy::defaultPort));
    QCOMPARE(model.defaultHttpPort(), QString(protocols::tProxy::defaultHttpPort));
    QCOMPARE(model.defaultWorkers(), QString(protocols::tProxy::defaultWorkers));
    QCOMPARE(model.maxWorkers(), protocols::tProxy::maxWorkers);
    QCOMPARE(model.carrierModeHttps(), QString(protocols::tProxy::carrierModeHttps));
}

void TestTProxyConfigModel::setPort()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    model.setPort("8443");

    QCOMPARE(model.getPort(), QString("8443"));
    QCOMPARE(spy.count(), 1);

    model.setPort("8443");
    QCOMPARE(spy.count(), 1);

    model.setPort("443");
    QCOMPARE(model.getPort(), QString("443"));
    QCOMPARE(spy.count(), 2);

    model.setPort("12a34");

    QCOMPARE(model.getPort(), QString("1234"));
    QCOMPARE(spy.count(), 3);
}

void TestTProxyConfigModel::setHttpPort()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    model.setHttpPort("8080");

    QCOMPARE(model.getHttpPort(), QString("8080"));
    QCOMPARE(spy.count(), 1);

    model.setHttpPort("8080");
    QCOMPARE(spy.count(), 1);

    model.setHttpPort("80");
    QCOMPARE(model.getHttpPort(), QString("80"));
    QCOMPARE(spy.count(), 2);
}

void TestTProxyConfigModel::setSecret()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    const QString secret("0123456789abcdef0123456789abcdef");

    model.setSecret(secret);

    QCOMPARE(model.getSecret(), secret);
    QCOMPARE(spy.count(), 1);

    model.setSecret(secret);
    QCOMPARE(spy.count(), 1);

    model.setSecret("");
    QCOMPARE(model.getSecret(), secret);
    QCOMPARE(spy.count(), 1);
}

void TestTProxyConfigModel::validateAndSetSecret()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    const QString validSecret("0123456789abcdef0123456789abcdef");

    QVERIFY(model.validateAndSetSecret(validSecret));

    QCOMPARE(model.getSecret(), validSecret);
    QCOMPARE(spy.count(), 1);

    QVERIFY(model.validateAndSetSecret(validSecret));
    QCOMPARE(spy.count(), 1);

    QVERIFY(!model.validateAndSetSecret("invalid"));
    QVERIFY(!model.validateAndSetSecret("0123456789abcdef"));
    QVERIFY(!model.validateAndSetSecret("0123456789abcdef0123456789abcdefg"));

    QCOMPARE(model.getSecret(), validSecret);
    QCOMPARE(spy.count(), 1);
}

void TestTProxyConfigModel::generateSecret()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    model.generateSecret();

    const QRegularExpression hex32("^[0-9a-f]{32}$");

    QVERIFY(hex32.match(model.getSecret()).hasMatch());
    QCOMPARE(spy.count(), 1);

    const QString firstSecret = model.getSecret();

    model.generateSecret();

    QVERIFY(hex32.match(model.getSecret()).hasMatch());
    QCOMPARE(spy.count(), 2);

    Q_UNUSED(firstSecret);
}

void TestTProxyConfigModel::setHostname()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    model.setHostname("example.com");

    QCOMPARE(model.getHostname(), QString("example.com"));
    QCOMPARE(spy.count(), 1);

    model.setHostname("example.com");
    QCOMPARE(spy.count(), 1);

    model.setHostname("invalid hostname");

    QCOMPARE(model.getHostname(), QString("example.com"));
    QCOMPARE(spy.count(), 1);
}

void TestTProxyConfigModel::setAcmeEmail()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    model.setAcmeEmail("admin@example.com");

    QCOMPARE(model.getAcmeEmail(), QString("admin@example.com"));
    QCOMPARE(spy.count(), 1);

    model.setAcmeEmail("admin@example.com");
    QCOMPARE(spy.count(), 1);

    model.setAcmeEmail("invalid-email");

    QCOMPARE(model.getAcmeEmail(), QString("admin@example.com"));
    QCOMPARE(spy.count(), 1);
}

void TestTProxyConfigModel::setCarrierMode()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    const QString mode = protocols::tProxy::carrierModeWebsocket;

    model.setCarrierMode(mode);

    QCOMPARE(model.getCarrierMode(), mode);
    QCOMPARE(spy.count(), 1);

    model.setCarrierMode(mode);
    QCOMPARE(spy.count(), 1);

    model.setCarrierMode("invalid-mode");

    QCOMPARE(model.getCarrierMode(), mode);
    QCOMPARE(spy.count(), 1);
}

void TestTProxyConfigModel::setWorkers()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    model.setWorkers("4");

    QCOMPARE(model.getWorkers(), QString("4"));
    QCOMPARE(spy.count(), 1);

    model.setWorkers("4");
    QCOMPARE(spy.count(), 1);

    model.setWorkers("abc");

    QCOMPARE(model.getWorkers(), model.defaultWorkers());
    QCOMPARE(spy.count(), 2);

    model.setWorkers("999999");

    QCOMPARE(model.getWorkers(), QString::number(model.maxWorkers()));
    QCOMPARE(spy.count(), 3);
}

void TestTProxyConfigModel::setEnabled()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    model.setEnabled(false);

    QCOMPARE(model.isEnabled(), false);
    QCOMPARE(spy.count(), 1);

    model.setEnabled(false);
    QCOMPARE(spy.count(), 1);

    model.setEnabled(true);

    QCOMPARE(model.isEnabled(), true);
    QCOMPARE(spy.count(), 2);
}

void TestTProxyConfigModel::updateModelFromProtocolConfig()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    TProxyProtocolConfig config;
    config.port = "8443";
    config.httpPort = "8080";
    config.secret = "0123456789abcdef0123456789abcdef";
    config.hostname = "example.com";
    config.acmeEmail = "admin@example.com";
    config.carrierMode = protocols::tProxy::carrierModeWebsocket;
    config.workers = "4";
    config.isEnabled = false;
    config.tgLink = "https://t.me/example";
    config.tmeLink = "https://t.me/example?start=proxy";

    model.updateModel(DockerContainer::TProxy, config);

    QCOMPARE(model.getPort(), config.port);
    QCOMPARE(model.getHttpPort(), config.httpPort);
    QCOMPARE(model.getSecret(), config.secret);
    QCOMPARE(model.getHostname(), config.hostname);
    QCOMPARE(model.getAcmeEmail(), config.acmeEmail);
    QCOMPARE(model.getCarrierMode(), config.carrierMode);
    QCOMPARE(model.getWorkers(), config.workers);
    QCOMPARE(model.isEnabled(), config.isEnabled);
    QCOMPARE(model.tgLink(), config.tgLink);
    QCOMPARE(model.tmeLink(), config.tmeLink);

    QCOMPARE(spy.count(), 1);
}

void TestTProxyConfigModel::updateModelFromJson()
{
    TProxyConfigModel model;
    QSignalSpy spy(&model, &TProxyConfigModel::changed);

    TProxyProtocolConfig config;
    config.port = "8443";
    config.httpPort = "8080";
    config.secret = "0123456789abcdef0123456789abcdef";
    config.hostname = "example.com";

    QJsonObject json;
    json.insert(configKey::tproxy, config.toJson());

    model.updateModel(json);

    QCOMPARE(model.getPort(), config.port);
    QCOMPARE(model.getHttpPort(), config.httpPort);
    QCOMPARE(model.getSecret(), config.secret);
    QCOMPARE(model.getHostname(), config.hostname);

    QCOMPARE(spy.count(), 1);
}

void TestTProxyConfigModel::updateModelAppliesDefaults()
{
    TProxyConfigModel model;

    TProxyProtocolConfig config;

    QJsonObject json;
    json.insert(configKey::tproxy, config.toJson());

    model.updateModel(json);

    QCOMPARE(model.getPort(), model.defaultPort());
    QCOMPARE(model.getHttpPort(), model.defaultHttpPort());
    QCOMPARE(model.getCarrierMode(), model.carrierModeHttps());
    QCOMPARE(model.getWorkers(), model.defaultWorkers());
}

void TestTProxyConfigModel::getProtocolConfig()
{
    TProxyConfigModel model;

    TProxyProtocolConfig config;
    config.port = "8443";
    config.httpPort = "8080";
    config.secret = "0123456789abcdef0123456789abcdef";
    config.hostname = "example.com";
    config.acmeEmail = "admin@example.com";
    config.carrierMode = protocols::tProxy::carrierModeHttps;
    config.workers = "4";
    config.isEnabled = false;

    model.updateModel(DockerContainer::TProxy, config);

    const TProxyProtocolConfig result = model.getProtocolConfig();

    QCOMPARE(result.port, config.port);
    QCOMPARE(result.httpPort, config.httpPort);
    QCOMPARE(result.secret, config.secret);
    QCOMPARE(result.hostname, config.hostname);
    QCOMPARE(result.acmeEmail, config.acmeEmail);
    QCOMPARE(result.carrierMode, config.carrierMode);
    QCOMPARE(result.workers, config.workers);
    QCOMPARE(result.isEnabled, config.isEnabled);
}

void TestTProxyConfigModel::getConfig()
{
    TProxyConfigModel model;

    TProxyProtocolConfig config;
    config.port = "8443";
    config.httpPort = "8080";
    config.hostname = "example.com";
    config.secret = "0123456789abcdef0123456789abcdef";

    QJsonObject json;
    json.insert("otherConfig", "preserved");
    json.insert(configKey::tproxy, config.toJson());

    model.updateModel(json);

    const QJsonObject result = model.getConfig();

    QVERIFY(result.contains(configKey::tproxy));
    QCOMPARE(result.value("otherConfig").toString(), QString("preserved"));

    const TProxyProtocolConfig restored = TProxyProtocolConfig::fromJson(result.value(configKey::tproxy).toObject());

    QCOMPARE(restored.port, config.port);
    QCOMPARE(restored.httpPort, config.httpPort);
    QCOMPARE(restored.hostname, config.hostname);
    QCOMPARE(restored.secret, config.secret);
}

void TestTProxyConfigModel::validateHostname()
{
    TProxyConfigModel model;

    QVERIFY(model.isValidHostname("example.com"));
    QVERIFY(model.isValidHostname("sub.example.com"));
    QVERIFY(model.isValidHostname("example-123.com"));

    QVERIFY(!model.isValidHostname(""));
    QVERIFY(!model.isValidHostname("example"));
    QVERIFY(!model.isValidHostname("invalid hostname"));
    QVERIFY(!model.isValidHostname("-example.com"));
    QVERIFY(!model.isValidHostname("example.com-"));
    QVERIFY(!model.isValidHostname(".example.com"));
}

void TestTProxyConfigModel::hostnameTypingIncomplete()
{
    TProxyConfigModel model;

    QVERIFY(model.isHostnameTypingIncomplete(""));
    QVERIFY(model.isHostnameTypingIncomplete("example"));
    QVERIFY(model.isHostnameTypingIncomplete("example."));
    QVERIFY(model.isHostnameTypingIncomplete(".example"));
    QVERIFY(model.isHostnameTypingIncomplete("-example"));

    QVERIFY(!model.isHostnameTypingIncomplete("example.com"));
}

void TestTProxyConfigModel::sanitizeHostname()
{
    TProxyConfigModel model;

    QCOMPARE(model.sanitizeHostnameFieldText(" Example.COM "), QString("example.com"));
    QCOMPARE(model.sanitizeHostnameFieldText("exa mple.com!"), QString("example.com"));
    QCOMPARE(model.sanitizeHostnameFieldText(".example.com"), QString("example.com"));
}

void TestTProxyConfigModel::validateAcmeEmail()
{
    TProxyConfigModel model;

    QVERIFY(model.isValidAcmeEmail("admin@example.com"));
    QVERIFY(model.isValidAcmeEmail("user.name+tag@example.co.uk"));

    QVERIFY(!model.isValidAcmeEmail(""));
    QVERIFY(!model.isValidAcmeEmail("admin"));
    QVERIFY(!model.isValidAcmeEmail("admin@"));
    QVERIFY(!model.isValidAcmeEmail("admin@example"));
    QVERIFY(!model.isValidAcmeEmail("admin example.com"));
}

void TestTProxyConfigModel::acmeEmailTypingIncomplete()
{
    TProxyConfigModel model;

    QVERIFY(model.isAcmeEmailTypingIncomplete(""));
    QVERIFY(model.isAcmeEmailTypingIncomplete("admin"));
    QVERIFY(model.isAcmeEmailTypingIncomplete("admin@"));
    QVERIFY(model.isAcmeEmailTypingIncomplete("admin@example"));
    QVERIFY(model.isAcmeEmailTypingIncomplete("admin@example."));

    QVERIFY(!model.isAcmeEmailTypingIncomplete("admin@example.com"));
}

void TestTProxyConfigModel::sanitizeAcmeEmail()
{
    TProxyConfigModel model;

    QCOMPARE(model.sanitizeAcmeEmailFieldText("admin@example.com"), QString("admin@example.com"));
    QCOMPARE(model.sanitizeAcmeEmailFieldText("admin@@example.com"), QString("admin@example.com"));
    QCOMPARE(model.sanitizeAcmeEmailFieldText("admin! user@example.com"), QString("adminuser@example.com"));
}

void TestTProxyConfigModel::validateCarrierMode()
{
    TProxyConfigModel model;

    QVERIFY(model.isValidCarrierMode(protocols::tProxy::carrierModeHttps));
    QVERIFY(model.isValidCarrierMode(protocols::tProxy::carrierModeHttpsLanes));
    QVERIFY(model.isValidCarrierMode(protocols::tProxy::carrierModeWebsocket));
    QVERIFY(model.isValidCarrierMode(protocols::tProxy::carrierModeWebsocketLanes));

    QVERIFY(!model.isValidCarrierMode("invalid-mode"));
    QVERIFY(!model.isValidCarrierMode(""));
}

void TestTProxyConfigModel::carrierModeLabel()
{
    TProxyConfigModel model;

    QCOMPARE(model.carrierModeLabel(protocols::tProxy::carrierModeHttps), QString("HTTPS"));
    QCOMPARE(model.carrierModeLabel(protocols::tProxy::carrierModeHttpsLanes), QString("HTTPS lanes"));
    QCOMPARE(model.carrierModeLabel(protocols::tProxy::carrierModeWebsocket), QString("WebSocket"));
    QCOMPARE(model.carrierModeLabel(protocols::tProxy::carrierModeWebsocketLanes), QString("WebSocket lanes"));
    QCOMPARE(model.carrierModeLabel("unknown"), QString("HTTPS"));
}

void TestTProxyConfigModel::sanitizeWorkers()
{
    TProxyConfigModel model;

    QCOMPARE(model.sanitizeWorkersFieldText("4"), QString("4"));
    QCOMPARE(model.sanitizeWorkersFieldText("abc"), model.defaultWorkers());
    QCOMPARE(model.sanitizeWorkersFieldText("0"), model.defaultWorkers());
    QCOMPARE(model.sanitizeWorkersFieldText("999999"), QString::number(model.maxWorkers()));
    QCOMPARE(model.sanitizeWorkersFieldText("4abc"), QString("4"));
}

void TestTProxyConfigModel::sanitizePort()
{
    TProxyConfigModel model;

    QCOMPARE(model.sanitizePortFieldText("12a34"), QString("1234"));
    QCOMPARE(model.sanitizePortFieldText("123456"), QString("12345"));
    QCOMPARE(model.sanitizePortFieldText("abc"), QString());
    QCOMPARE(model.sanitizePortFieldText("8443"), QString("8443"));
}

QTEST_GUILESS_MAIN(TestTProxyConfigModel)
#include "testTProxyConfigModel.moc"
