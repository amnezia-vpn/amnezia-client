#include <QRegularExpression>
#include <QSignalSpy>
#include <QtTest/QtTest>

#include "core/models/protocols/telemtProtocolConfig.h"
#include "core/utils/constants/configKeys.h"
#include "core/utils/constants/protocolConstants.h"
#include "ui/models/services/telemtConfigModel.h"

using namespace amnezia;

class TestTelemtConfigModel : public QObject
{
    Q_OBJECT

private slots:
    void initialState();
    void defaultValues();

    void setPort();
    void setSecret();
    void validateAndSetSecret();
    void generateSecret();

    void setTag();
    void setPublicHost();
    void setTransportMode();
    void setTlsDomain();

    void setWorkers();
    void setWorkersMode();

    void setNatEnabled();
    void setNatInternalIp();
    void setNatExternalIp();

    void setAdditionalSecrets();
    void addAdditionalSecret();
    void removeAdditionalSecret();
    void additionalSecretsList();

    void setEnabled();
    void setMaskEnabled();
    void setUseMiddleProxy();
    void setTlsEmulation();
    void setUserName();

    void updateModelFromProtocolConfig();
    void updateModelFromJson();
    void updateModelAppliesDefaults();

    void getProtocolConfig();
    void getConfig();
    void publicHostFallsBackToFullConfig();

    void validatePublicHost();
    void publicHostTypingIncomplete();
    void publicHostInputAllowed();

    void validateMtProxyTag();
    void mtProxyTagTypingIncomplete();

    void validateFakeTlsDomain();
    void fakeTlsDomainTypingIncomplete();
    void fakeTlsDomainInputAllowed();

    void validateOptionalIpv4();

    void sanitizePortFieldText();
    void sanitizePublicHostFieldText();
    void sanitizeMtProxyTagFieldText();
    void sanitizeFakeTlsDomainFieldText();
    void sanitizeOptionalIpv4FieldText();

    void generateQrCode();
};

void TestTelemtConfigModel::initialState()
{
    TelemtConfigModel model;

    QCOMPARE(model.port(), model.defaultPort());
    QCOMPARE(model.secret(), QString());
    QCOMPARE(model.tag(), QString());
    QCOMPARE(model.tgLink(), QString());
    QCOMPARE(model.tmeLink(), QString());

    QCOMPARE(model.isEnabled(), true);
    QCOMPARE(model.publicHost(), QString());
    QCOMPARE(model.transportMode(), model.transportModeStandard());
    QCOMPARE(model.tlsDomain(), QString());

    QCOMPARE(model.additionalSecrets(), QStringList());

    QCOMPARE(model.workersMode(), model.workersModeAuto());
    QCOMPARE(model.workers(), model.defaultWorkers());

    QCOMPARE(model.natEnabled(), false);
    QCOMPARE(model.natInternalIp(), QString());
    QCOMPARE(model.natExternalIp(), QString());

    QCOMPARE(model.maskEnabled(), true);
    QCOMPARE(model.useMiddleProxy(), true);
    QCOMPARE(model.tlsEmulation(), false);

    QCOMPARE(model.userName(), QString(protocols::telemt::defaultUserName));
}

void TestTelemtConfigModel::defaultValues()
{
    TelemtConfigModel model;

    QCOMPARE(model.defaultPort(), QString(protocols::telemt::defaultPort));
    QCOMPARE(model.defaultTlsDomain(), QString(protocols::telemt::defaultTlsDomain));
    QCOMPARE(model.defaultWorkers(), QString(protocols::telemt::defaultWorkers));
    QCOMPARE(model.maxWorkers(), protocols::telemt::maxWorkers);
    QCOMPARE(model.transportModeStandard(), QString(protocols::telemt::transportModeStandard));
    QCOMPARE(model.transportModeFakeTLS(), QString(protocols::telemt::transportModeFakeTLS));
    QCOMPARE(model.workersModeAuto(), QString(protocols::telemt::workersModeAuto));
    QCOMPARE(model.workersModeManual(), QString(protocols::telemt::workersModeManual));
    QCOMPARE(model.mtProxyBotTagHexLength(), protocols::telemt::botTagHexLength);
}

void TestTelemtConfigModel::setPort()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setPort("8443");

    QCOMPARE(model.port(), QString("8443"));
    QCOMPARE(spy.count(), 1);

    model.setPort("8443");
    QCOMPARE(spy.count(), 1);

    model.setPort("443");

    QCOMPARE(model.port(), QString("443"));
    QCOMPARE(spy.count(), 2);

    model.setPort("invalid");

    QCOMPARE(model.port(), QString("invalid"));
    QCOMPARE(spy.count(), 3);
}

void TestTelemtConfigModel::setSecret()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setSecret("0123456789abcdef0123456789abcdef");

    QCOMPARE(model.secret(), QString("0123456789abcdef0123456789abcdef"));
    QCOMPARE(spy.count(), 1);

    model.setSecret("0123456789abcdef0123456789abcdef");
    QCOMPARE(spy.count(), 1);

    model.setSecret("");

    QCOMPARE(model.secret(), QString("0123456789abcdef0123456789abcdef"));
    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::validateAndSetSecret()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    const QString validSecret = "0123456789abcdef0123456789abcdef";

    QVERIFY(model.validateAndSetSecret(validSecret));

    QCOMPARE(model.secret(), validSecret);
    QCOMPARE(spy.count(), 1);

    QVERIFY(model.validateAndSetSecret("ABCDEF0123456789ABCDEF0123456789"));

    QCOMPARE(spy.count(), 2);

    QVERIFY(!model.validateAndSetSecret("invalid"));
    QVERIFY(!model.validateAndSetSecret("0123456789abcdef"));
    QVERIFY(!model.validateAndSetSecret("0123456789abcdef0123456789abcdefg"));

    QCOMPARE(spy.count(), 2);
}

void TestTelemtConfigModel::generateSecret()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.generateSecret();

    const QRegularExpression hex32("^[0-9a-f]{32}$");

    QVERIFY(hex32.match(model.secret()).hasMatch());
    QCOMPARE(spy.count(), 1);

    model.generateSecret();

    QVERIFY(hex32.match(model.secret()).hasMatch());
    QCOMPARE(spy.count(), 2);
}

void TestTelemtConfigModel::setTag()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    const QString tag(model.mtProxyBotTagHexLength(), 'a');

    model.setTag(tag);

    QCOMPARE(model.tag(), tag);
    QCOMPARE(spy.count(), 1);

    model.setTag(tag);
    QCOMPARE(spy.count(), 1);

    model.setTag("invalid-tag");

    QCOMPARE(model.tag(), tag);
    QCOMPARE(spy.count(), 1);

    model.setTag("0x" + tag);

    QCOMPARE(model.tag(), tag);
    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::setPublicHost()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setPublicHost("example.com");

    QCOMPARE(model.publicHost(), QString("example.com"));
    QCOMPARE(spy.count(), 1);

    model.setPublicHost(" example.com ");

    QCOMPARE(spy.count(), 1);

    model.setPublicHost("invalid host");

    QCOMPARE(model.publicHost(), QString("example.com"));
    QCOMPARE(spy.count(), 1);

    model.setPublicHost("192.168.1.10");

    QCOMPARE(model.publicHost(), QString("192.168.1.10"));
    QCOMPARE(spy.count(), 2);
}

void TestTelemtConfigModel::setTransportMode()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setTransportMode(model.transportModeFakeTLS());

    QCOMPARE(model.transportMode(), model.transportModeFakeTLS());
    QCOMPARE(spy.count(), 1);

    model.setTransportMode(model.transportModeFakeTLS());

    QCOMPARE(spy.count(), 1);

    model.setTransportMode("custom-mode");

    QCOMPARE(model.transportMode(), QString("custom-mode"));
    QCOMPARE(spy.count(), 2);
}

void TestTelemtConfigModel::setTlsDomain()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setTlsDomain("example.com");

    QCOMPARE(model.tlsDomain(), QString("example.com"));
    QCOMPARE(spy.count(), 1);

    model.setTlsDomain(" example.com ");
    QCOMPARE(spy.count(), 1);

    model.setTlsDomain("invalid domain");

    QCOMPARE(model.tlsDomain(), QString("example.com"));
    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::setWorkers()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setWorkers("4");

    QCOMPARE(model.workers(), QString("4"));
    QCOMPARE(spy.count(), 1);

    model.setWorkers("4");
    QCOMPARE(spy.count(), 1);

    model.setWorkers("invalid");

    QCOMPARE(model.workers(), QString("invalid"));
    QCOMPARE(spy.count(), 2);
}

void TestTelemtConfigModel::setWorkersMode()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setWorkersMode(model.workersModeManual());

    QCOMPARE(model.workersMode(), model.workersModeManual());
    QCOMPARE(spy.count(), 1);

    model.setWorkersMode(model.workersModeManual());

    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::setNatEnabled()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setNatEnabled(true);

    QCOMPARE(model.natEnabled(), true);
    QCOMPARE(spy.count(), 1);

    model.setNatEnabled(true);
    QCOMPARE(spy.count(), 1);

    model.setNatEnabled(false);

    QCOMPARE(model.natEnabled(), false);
    QCOMPARE(spy.count(), 2);
}

void TestTelemtConfigModel::setNatInternalIp()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setNatInternalIp("192.168.1.10");

    QCOMPARE(model.natInternalIp(), QString("192.168.1.10"));
    QCOMPARE(spy.count(), 1);

    model.setNatInternalIp(" invalid-ip ");

    QCOMPARE(model.natInternalIp(), QString("192.168.1.10"));
    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::setNatExternalIp()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setNatExternalIp("203.0.113.10");

    QCOMPARE(model.natExternalIp(), QString("203.0.113.10"));
    QCOMPARE(spy.count(), 1);

    model.setNatExternalIp("invalid-ip");

    QCOMPARE(model.natExternalIp(), QString("203.0.113.10"));
    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::setAdditionalSecrets()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    const QStringList secrets { "0123456789abcdef0123456789abcdef", "abcdef0123456789abcdef0123456789" };

    model.setAdditionalSecrets(secrets);

    QCOMPARE(model.additionalSecrets(), secrets);
    QCOMPARE(spy.count(), 1);

    model.setAdditionalSecrets(secrets);
    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::addAdditionalSecret()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.addAdditionalSecret();

    QCOMPARE(model.additionalSecrets().size(), 1);

    const QRegularExpression hex32("^[0-9a-f]{32}$");

    QVERIFY(hex32.match(model.additionalSecrets().first()).hasMatch());
    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::removeAdditionalSecret()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setAdditionalSecrets({ "0123456789abcdef0123456789abcdef", "abcdef0123456789abcdef0123456789" });

    spy.clear();

    model.removeAdditionalSecret(0);

    QCOMPARE(model.additionalSecrets().size(), 1);
    QCOMPARE(model.additionalSecrets().first(), QString("abcdef0123456789abcdef0123456789"));
    QCOMPARE(spy.count(), 1);

    model.removeAdditionalSecret(-1);
    model.removeAdditionalSecret(10);

    QCOMPARE(model.additionalSecrets().size(), 1);
    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::additionalSecretsList()
{
    TelemtConfigModel model;

    model.setAdditionalSecrets({ "secret1", "", "secret2" });

    const QVariantList result = model.additionalSecretsList();

    QCOMPARE(result.size(), 2);
    QCOMPARE(result.at(0).toString(), QString("secret1"));
    QCOMPARE(result.at(1).toString(), QString("secret2"));
}

void TestTelemtConfigModel::setEnabled()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setEnabled(false);

    QCOMPARE(model.isEnabled(), false);
    QCOMPARE(spy.count(), 1);

    model.setEnabled(false);
    QCOMPARE(spy.count(), 1);

    model.setEnabled(true);

    QCOMPARE(model.isEnabled(), true);
    QCOMPARE(spy.count(), 2);
}

void TestTelemtConfigModel::setMaskEnabled()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setMaskEnabled(false);

    QCOMPARE(model.maskEnabled(), false);
    QCOMPARE(spy.count(), 1);

    model.setMaskEnabled(false);
    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::setUseMiddleProxy()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setUseMiddleProxy(false);

    QCOMPARE(model.useMiddleProxy(), false);
    QCOMPARE(spy.count(), 1);

    model.setUseMiddleProxy(false);
    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::setTlsEmulation()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setTlsEmulation(true);

    QCOMPARE(model.tlsEmulation(), true);
    QCOMPARE(spy.count(), 1);

    model.setTlsEmulation(true);
    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::setUserName()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    model.setUserName("customuser");

    QCOMPARE(model.userName(), QString("customuser"));
    QCOMPARE(spy.count(), 1);

    model.setUserName("customuser");
    QCOMPARE(spy.count(), 1);

    model.setUserName("");

    QCOMPARE(model.userName(), QString(protocols::telemt::defaultUserName));
    QCOMPARE(spy.count(), 2);
}


void TestTelemtConfigModel::updateModelFromProtocolConfig()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    TelemtProtocolConfig config;
    config.port = "8443";
    config.secret = "0123456789abcdef0123456789abcdef";
    config.tag = QString(32, 'a');
    config.tgLink = "tg://proxy?server=example.com";
    config.tmeLink = "https://t.me/proxy";
    config.isEnabled = false;
    config.publicHost = "example.com";
    config.transportMode = protocols::telemt::transportModeFakeTLS;
    config.tlsDomain = "example.com";
    config.additionalSecrets = { "abcdef0123456789abcdef0123456789" };
    config.workersMode = protocols::telemt::workersModeManual;
    config.workers = "4";
    config.natEnabled = true;
    config.natInternalIp = "192.168.1.10";
    config.natExternalIp = "203.0.113.10";
    config.maskEnabled = false;
    config.useMiddleProxy = false;
    config.tlsEmulation = true;
    config.userName = "customuser";

    model.updateModel(DockerContainer::Telemt, config);

    QCOMPARE(model.port(), config.port);
    QCOMPARE(model.secret(), config.secret);
    QCOMPARE(model.tag(), config.tag);
    QCOMPARE(model.tgLink(), config.tgLink);
    QCOMPARE(model.tmeLink(), config.tmeLink);
    QCOMPARE(model.isEnabled(), config.isEnabled);
    QCOMPARE(model.publicHost(), config.publicHost);
    QCOMPARE(model.transportMode(), config.transportMode);
    QCOMPARE(model.tlsDomain(), config.tlsDomain);
    QCOMPARE(model.additionalSecrets(), config.additionalSecrets);
    QCOMPARE(model.workersMode(), config.workersMode);
    QCOMPARE(model.workers(), config.workers);
    QCOMPARE(model.natEnabled(), config.natEnabled);
    QCOMPARE(model.natInternalIp(), config.natInternalIp);
    QCOMPARE(model.natExternalIp(), config.natExternalIp);
    QCOMPARE(model.maskEnabled(), config.maskEnabled);
    QCOMPARE(model.useMiddleProxy(), config.useMiddleProxy);
    QCOMPARE(model.tlsEmulation(), config.tlsEmulation);
    QCOMPARE(model.userName(), config.userName);

    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::updateModelFromJson()
{
    TelemtConfigModel model;
    QSignalSpy spy(&model, &TelemtConfigModel::changed);

    TelemtProtocolConfig config;
    config.port = "8443";
    config.secret = "0123456789abcdef0123456789abcdef";
    config.publicHost = "example.com";
    config.userName = "customuser";

    QJsonObject json;
    json.insert(QString(configKey::telemt), config.toJson());

    model.updateModel(json);

    QCOMPARE(model.port(), config.port);
    QCOMPARE(model.secret(), config.secret);
    QCOMPARE(model.publicHost(), config.publicHost);
    QCOMPARE(model.userName(), config.userName);

    QCOMPARE(spy.count(), 1);
}

void TestTelemtConfigModel::updateModelAppliesDefaults()
{
    TelemtConfigModel model;

    TelemtProtocolConfig config;

    model.updateModel(DockerContainer::Telemt, config);

    QCOMPARE(model.port(), model.defaultPort());
    QCOMPARE(model.transportMode(), model.transportModeStandard());
    QCOMPARE(model.workersMode(), model.workersModeAuto());
    QCOMPARE(model.workers(), model.defaultWorkers());
    QCOMPARE(model.userName(), QString(protocols::telemt::defaultUserName));
}

void TestTelemtConfigModel::getProtocolConfig()
{
    TelemtConfigModel model;

    TelemtProtocolConfig config;
    config.port = "8443";
    config.secret = "0123456789abcdef0123456789abcdef";
    config.publicHost = "example.com";
    config.transportMode = protocols::telemt::transportModeFakeTLS;
    config.tlsDomain = "example.com";
    config.workers = "4";
    config.workersMode = protocols::telemt::workersModeManual;
    config.natEnabled = true;
    config.natInternalIp = "192.168.1.10";
    config.natExternalIp = "203.0.113.10";
    config.maskEnabled = false;
    config.useMiddleProxy = false;
    config.tlsEmulation = true;
    config.userName = "customuser";

    model.updateModel(DockerContainer::Telemt, config);

    const TelemtProtocolConfig result = model.getProtocolConfig();

    QCOMPARE(result.port, config.port);
    QCOMPARE(result.secret, config.secret);
    QCOMPARE(result.publicHost, config.publicHost);
    QCOMPARE(result.transportMode, config.transportMode);
    QCOMPARE(result.tlsDomain, config.tlsDomain);
    QCOMPARE(result.workers, config.workers);
    QCOMPARE(result.workersMode, config.workersMode);
    QCOMPARE(result.natEnabled, config.natEnabled);
    QCOMPARE(result.natInternalIp, config.natInternalIp);
    QCOMPARE(result.natExternalIp, config.natExternalIp);
    QCOMPARE(result.maskEnabled, config.maskEnabled);
    QCOMPARE(result.useMiddleProxy, config.useMiddleProxy);
    QCOMPARE(result.tlsEmulation, config.tlsEmulation);
    QCOMPARE(result.userName, config.userName);
}

void TestTelemtConfigModel::getConfig()
{
    TelemtConfigModel model;

    TelemtProtocolConfig config;
    config.port = "8443";
    config.secret = "0123456789abcdef0123456789abcdef";
    config.userName = "customuser";

    QJsonObject json;
    json.insert("otherConfig", "preserved");
    json.insert(QString(configKey::telemt), config.toJson());

    model.updateModel(json);

    const QJsonObject result = model.getConfig();

    QVERIFY(result.contains(QString(configKey::telemt)));
    QCOMPARE(result.value("otherConfig").toString(), QString("preserved"));

    const TelemtProtocolConfig restored = TelemtProtocolConfig::fromJson(result.value(QString(configKey::telemt)).toObject());

    QCOMPARE(restored.port, config.port);
    QCOMPARE(restored.secret, config.secret);
    QCOMPARE(restored.userName, config.userName);
}

void TestTelemtConfigModel::publicHostFallsBackToFullConfig()
{
    TelemtConfigModel model;

    QJsonObject json;
    json.insert(QString(configKey::hostName), "server.example.com");
    json.insert(QString(configKey::telemt), TelemtProtocolConfig().toJson());

    model.updateModel(json);

    QCOMPARE(model.publicHost(), QString("server.example.com"));
    QCOMPARE(model.getPublicHost(), QString());
}


void TestTelemtConfigModel::validatePublicHost()
{
    TelemtConfigModel model;

    QVERIFY(model.isValidPublicHost("example.com"));
    QVERIFY(model.isValidPublicHost("sub.example.com"));
    QVERIFY(model.isValidPublicHost("192.168.1.1"));
    QVERIFY(model.isValidPublicHost("2001:db8::1"));
    QVERIFY(model.isValidPublicHost(""));

    QVERIFY(!model.isValidPublicHost("invalid host"));
    QVERIFY(!model.isValidPublicHost("999.999.999.999"));
    QVERIFY(!model.isValidPublicHost("127.0.0.1"));
    QVERIFY(!model.isValidPublicHost("0.0.0.0"));
    QVERIFY(!model.isValidPublicHost("12345"));
}

void TestTelemtConfigModel::publicHostTypingIncomplete()
{
    TelemtConfigModel model;

    QVERIFY(!model.isPublicHostTypingIncomplete(""));

    QVERIFY(model.isPublicHostTypingIncomplete("example"));
    QVERIFY(model.isPublicHostTypingIncomplete("192.168."));
    QVERIFY(model.isPublicHostTypingIncomplete("2001:db8:"));

    QVERIFY(!model.isPublicHostTypingIncomplete("example.com"));
    QVERIFY(!model.isPublicHostTypingIncomplete("192.168.1.1"));
}

void TestTelemtConfigModel::publicHostInputAllowed()
{
    TelemtConfigModel model;

    QVERIFY(model.isPublicHostInputAllowed("example.com"));
    QVERIFY(model.isPublicHostInputAllowed("192.168.1.1"));

    QVERIFY(!model.isPublicHostInputAllowed("example domain"));
    QVERIFY(!model.isPublicHostInputAllowed("example.com/path"));
}

void TestTelemtConfigModel::validateMtProxyTag()
{
    TelemtConfigModel model;

    const QString validTag(model.mtProxyBotTagHexLength(), 'a');

    QVERIFY(model.isValidMtProxyTag(validTag));
    QVERIFY(model.isValidMtProxyTag(""));
    QVERIFY(model.isValidMtProxyTag(QString(32, 'A')));

    QVERIFY(!model.isValidMtProxyTag("invalid"));
    QVERIFY(!model.isValidMtProxyTag("123456"));
    QVERIFY(!model.isValidMtProxyTag(QString(33, 'a')));
}

void TestTelemtConfigModel::mtProxyTagTypingIncomplete()
{
    TelemtConfigModel model;

    QVERIFY(model.isMtProxyTagTypingIncomplete(""));
    QVERIFY(model.isMtProxyTagTypingIncomplete("abc"));

    QVERIFY(!model.isMtProxyTagTypingIncomplete("invalid"));
    QVERIFY(!model.isMtProxyTagTypingIncomplete(QString(model.mtProxyBotTagHexLength(), 'a')));
}

void TestTelemtConfigModel::validateFakeTlsDomain()
{
    TelemtConfigModel model;

    QVERIFY(model.isValidFakeTlsDomain("example.com"));
    QVERIFY(model.isValidFakeTlsDomain("sub.example.com"));
    QVERIFY(model.isValidFakeTlsDomain(""));

    QVERIFY(!model.isValidFakeTlsDomain("192.168.1.1"));
    QVERIFY(!model.isValidFakeTlsDomain("invalid domain"));
    QVERIFY(!model.isValidFakeTlsDomain("12345"));
}

void TestTelemtConfigModel::fakeTlsDomainTypingIncomplete()
{
    TelemtConfigModel model;

    QVERIFY(model.isFakeTlsDomainTypingIncomplete(""));
    QVERIFY(model.isFakeTlsDomainTypingIncomplete("example"));
    QVERIFY(model.isFakeTlsDomainTypingIncomplete("example."));

    QVERIFY(!model.isFakeTlsDomainTypingIncomplete("example.com"));
    QVERIFY(!model.isFakeTlsDomainTypingIncomplete("invalid domain"));
}

void TestTelemtConfigModel::fakeTlsDomainInputAllowed()
{
    TelemtConfigModel model;

    QVERIFY(model.isFakeTlsDomainInputAllowed("example.com"));
    QVERIFY(model.isFakeTlsDomainInputAllowed("sub-domain.example.com"));

    QVERIFY(!model.isFakeTlsDomainInputAllowed("example.com/path"));
    QVERIFY(!model.isFakeTlsDomainInputAllowed("example domain"));
}

void TestTelemtConfigModel::validateOptionalIpv4()
{
    TelemtConfigModel model;

    QVERIFY(model.isValidOptionalIpv4("192.168.1.1"));
    QVERIFY(model.isValidOptionalIpv4("203.0.113.10"));
    QVERIFY(model.isValidOptionalIpv4(""));

    QVERIFY(!model.isValidOptionalIpv4("999.999.999.999"));
    QVERIFY(!model.isValidOptionalIpv4("example.com"));
    QVERIFY(!model.isValidOptionalIpv4("2001:db8::1"));
}

void TestTelemtConfigModel::sanitizePortFieldText()
{
    TelemtConfigModel model;

    QCOMPARE(model.sanitizePortFieldText("12a34"), QString("1234"));
    QCOMPARE(model.sanitizePortFieldText("123456"), QString("12345"));
    QCOMPARE(model.sanitizePortFieldText("abc"), QString());
}

void TestTelemtConfigModel::sanitizePublicHostFieldText()
{
    TelemtConfigModel model;

    QCOMPARE(model.sanitizePublicHostFieldText("exa mple.com!"), QString("example.com"));
    QCOMPARE(model.sanitizePublicHostFieldText("192.168.1.1"), QString("192.168.1.1"));
    QCOMPARE(model.sanitizePublicHostFieldText("example.com"), QString("example.com"));
}

void TestTelemtConfigModel::sanitizeMtProxyTagFieldText()
{
    TelemtConfigModel model;

    const QString tag(32, 'a');

    QCOMPARE(model.sanitizeMtProxyTagFieldText("0x" + tag), tag);
    QCOMPARE(model.sanitizeMtProxyTagFieldText("ab-cd"), QString("abcd"));
}

void TestTelemtConfigModel::sanitizeFakeTlsDomainFieldText()
{
    TelemtConfigModel model;

    QCOMPARE(model.sanitizeFakeTlsDomainFieldText("https://www.example.com/path"), QString("example.com"));
    QCOMPARE(model.sanitizeFakeTlsDomainFieldText("http://example.com:443"), QString("example.com"));
    QCOMPARE(model.sanitizeFakeTlsDomainFieldText("example.com!"), QString("example.com"));
}

void TestTelemtConfigModel::sanitizeOptionalIpv4FieldText()
{
    TelemtConfigModel model;

    QCOMPARE(model.sanitizeOptionalIpv4FieldText("192a.168.1.1"), QString("192.168.1.1"));
    QCOMPARE(model.sanitizeOptionalIpv4FieldText("203.0.113.10"), QString("203.0.113.10"));
}

void TestTelemtConfigModel::generateQrCode()
{
    TelemtConfigModel model;

    QCOMPARE(model.generateQrCode(""), QString());

    const QString result = model.generateQrCode("tg://proxy?server=example.com");

    QVERIFY(!result.isEmpty());
}

QTEST_GUILESS_MAIN(TestTelemtConfigModel)
#include "testTelemtConfigModel.moc"
