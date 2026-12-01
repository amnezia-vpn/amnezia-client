#include <QRegularExpression>
#include <QSignalSpy>
#include <QtTest/QtTest>

#include "core/utils/constants/configKeys.h"
#include "core/utils/constants/protocolConstants.h"
#include "ui/models/services/mtProxyConfigModel.h"

using namespace amnezia;

class TestMtProxyConfigModel : public QObject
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

    void setAdditionalSecrets();
    void addAdditionalSecret();
    void removeAdditionalSecret();
    void additionalSecretsList();

    void generateQrCode();

    void setWorkers();
    void setWorkersMode();

    void setNatEnabled();
    void setNatInternalIp();
    void setNatExternalIp();

    void setEnabled();

    void updateModelFromProtocolConfig();
    void updateModelFromJson();
    void updateModelAppliesDefaults();

    void getProtocolConfig();
    void getConfig();

    void validatePublicHost();
    void validateMtProxyTag();
    void validateFakeTlsDomain();
    void validateOptionalIpv4();

    void sanitizePortFieldText();
    void sanitizePublicHostFieldText();
    void sanitizeMtProxyTagFieldText();
    void sanitizeOptionalIpv4FieldText();
    void normalizeFakeTlsDomainInput();
    void sanitizeFakeTlsDomainFieldText();

    void typingIncomplete();
    void defaultGetters();
};

void TestMtProxyConfigModel::initialState()
{
    MtProxyConfigModel model;

    QCOMPARE(model.port(), model.defaultPort());
    QCOMPARE(model.secret(), QString());
    QCOMPARE(model.tag(), QString());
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
}

void TestMtProxyConfigModel::defaultValues()
{
    MtProxyConfigModel model;

    QCOMPARE(model.defaultPort(), QString(protocols::mtProxy::defaultPort));
    QCOMPARE(model.defaultWorkers(), QString(protocols::mtProxy::defaultWorkers));
    QCOMPARE(model.defaultTlsDomain(), QString(protocols::mtProxy::defaultTlsDomain));
    QCOMPARE(model.transportModeStandard(), QString(protocols::mtProxy::transportModeStandard));
    QCOMPARE(model.transportModeFakeTLS(), QString(protocols::mtProxy::transportModeFakeTLS));
    QCOMPARE(model.workersModeAuto(), QString(protocols::mtProxy::workersModeAuto));
    QCOMPARE(model.workersModeManual(), QString(protocols::mtProxy::workersModeManual));
    QCOMPARE(model.mtProxyBotTagHexLength(), protocols::mtProxy::botTagHexLength);
    QCOMPARE(model.maxWorkers(), protocols::mtProxy::maxWorkers);
}

void TestMtProxyConfigModel::setPort()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.setPort("443");

    QCOMPARE(model.port(), QString("443"));
    QCOMPARE(spy.count(), 1);

    model.setPort("443");

    QCOMPARE(spy.count(), 1);

    model.setPort("8443");

    QCOMPARE(model.port(), QString("8443"));
    QCOMPARE(spy.count(), 2);
}

void TestMtProxyConfigModel::setSecret()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.setSecret("0123456789abcdef0123456789abcdef");

    QCOMPARE(model.secret(), QString("0123456789abcdef0123456789abcdef"));
    QCOMPARE(spy.count(), 1);

    model.setSecret("0123456789abcdef0123456789abcdef");
    QCOMPARE(spy.count(), 1);

    model.setSecret("");
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::validateAndSetSecret()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    QVERIFY(model.validateAndSetSecret("0123456789abcdef0123456789abcdef"));

    QCOMPARE(model.secret(), QString("0123456789abcdef0123456789abcdef"));
    QCOMPARE(spy.count(), 1);

    QVERIFY(!model.validateAndSetSecret("invalid"));
    QVERIFY(!model.validateAndSetSecret("0123456789abcdef"));
    QVERIFY(!model.validateAndSetSecret("0123456789abcdef0123456789abcdefg"));

    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::generateSecret()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.generateSecret();

    const QRegularExpression hex32("^[0-9a-f]{32}$");

    QVERIFY(hex32.match(model.secret()).hasMatch());
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::setTag()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    const QString tag(model.mtProxyBotTagHexLength(), 'a');

    model.setTag(tag);

    QCOMPARE(model.tag(), tag);
    QCOMPARE(spy.count(), 1);

    model.setTag(tag);
    QCOMPARE(spy.count(), 1);

    model.setTag("invalid-tag");
    QCOMPARE(model.tag(), tag);
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::setPublicHost()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.setPublicHost("example.com");

    QCOMPARE(model.publicHost(), QString("example.com"));
    QCOMPARE(spy.count(), 1);

    model.setPublicHost("example.com");
    QCOMPARE(spy.count(), 1);

    model.setPublicHost("invalid host");
    QCOMPARE(model.publicHost(), QString("example.com"));
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::setTransportMode()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.setTransportMode(model.transportModeFakeTLS());

    QCOMPARE(model.transportMode(), model.transportModeFakeTLS());
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::setTlsDomain()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.setTlsDomain("example.com");

    QCOMPARE(model.tlsDomain(), QString("example.com"));
    QCOMPARE(spy.count(), 1);

    model.setTlsDomain("example.com");
    QCOMPARE(spy.count(), 1);

    model.setTlsDomain("invalid domain");
    QCOMPARE(model.tlsDomain(), QString("example.com"));
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::setAdditionalSecrets()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    const QStringList secrets { "0123456789abcdef0123456789abcdef", "abcdef0123456789abcdef0123456789" };

    model.setAdditionalSecrets(secrets);

    QCOMPARE(model.additionalSecrets(), secrets);
    QCOMPARE(spy.count(), 1);

    model.setAdditionalSecrets(secrets);
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::addAdditionalSecret()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.addAdditionalSecret();

    QCOMPARE(model.additionalSecrets().size(), 1);

    const QRegularExpression hex32("^[0-9a-f]{32}$");

    QVERIFY(hex32.match(model.additionalSecrets().first()).hasMatch());
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::removeAdditionalSecret()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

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

void TestMtProxyConfigModel::additionalSecretsList()
{
    MtProxyConfigModel model;

    model.setAdditionalSecrets({ "secret1", "", "secret2" });

    const QVariantList result = model.additionalSecretsList();

    QCOMPARE(result.size(), 2);
    QCOMPARE(result.at(0).toString(), QString("secret1"));
    QCOMPARE(result.at(1).toString(), QString("secret2"));
}

void TestMtProxyConfigModel::generateQrCode()
{
    MtProxyConfigModel model;

    QCOMPARE(model.generateQrCode(""), QString());

    const QString result = model.generateQrCode("test");

    QVERIFY(!result.isEmpty());
}

void TestMtProxyConfigModel::setWorkers()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.setWorkers("4");

    QCOMPARE(model.workers(), QString("4"));
    QCOMPARE(spy.count(), 1);

    model.setWorkers("4");
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::setWorkersMode()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.setWorkersMode(model.workersModeManual());

    QCOMPARE(model.workersMode(), model.workersModeManual());
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::setNatEnabled()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.setNatEnabled(true);

    QCOMPARE(model.natEnabled(), true);
    QCOMPARE(spy.count(), 1);

    model.setNatEnabled(true);
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::setNatInternalIp()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.setNatInternalIp("192.168.1.10");

    QCOMPARE(model.natInternalIp(), QString("192.168.1.10"));
    QCOMPARE(spy.count(), 1);

    model.setNatInternalIp("invalid-ip");

    QCOMPARE(model.natInternalIp(), QString("192.168.1.10"));
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::setNatExternalIp()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.setNatExternalIp("203.0.113.10");

    QCOMPARE(model.natExternalIp(), QString("203.0.113.10"));
    QCOMPARE(spy.count(), 1);

    model.setNatExternalIp("invalid-ip");

    QCOMPARE(model.natExternalIp(), QString("203.0.113.10"));
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::setEnabled()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    model.setEnabled(false);

    QCOMPARE(model.isEnabled(), false);
    QCOMPARE(spy.count(), 1);

    model.setEnabled(false);
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::updateModelFromProtocolConfig()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    MtProxyProtocolConfig config;
    config.port = "443";
    config.secret = "0123456789abcdef0123456789abcdef";
    config.publicHost = "example.com";
    config.transportMode = protocols::mtProxy::transportModeFakeTLS;
    config.tlsDomain = "example.com";
    config.workers = "4";
    config.workersMode = protocols::mtProxy::workersModeManual;
    config.natEnabled = true;
    config.natInternalIp = "192.168.1.10";
    config.natExternalIp = "203.0.113.10";

    model.updateModel(DockerContainer::MtProxy, config);

    QCOMPARE(model.port(), config.port);
    QCOMPARE(model.secret(), config.secret);
    QCOMPARE(model.publicHost(), config.publicHost);
    QCOMPARE(model.transportMode(), config.transportMode);
    QCOMPARE(model.tlsDomain(), config.tlsDomain);
    QCOMPARE(model.workers(), config.workers);
    QCOMPARE(model.workersMode(), config.workersMode);
    QCOMPARE(model.natEnabled(), config.natEnabled);
    QCOMPARE(model.natInternalIp(), config.natInternalIp);
    QCOMPARE(model.natExternalIp(), config.natExternalIp);

    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::updateModelFromJson()
{
    MtProxyConfigModel model;
    QSignalSpy spy(&model, &MtProxyConfigModel::changed);

    MtProxyProtocolConfig config;
    config.port = "443";
    config.secret = "0123456789abcdef0123456789abcdef";
    config.publicHost = "example.com";

    QJsonObject json;
    json.insert(configKey::mtproxy, config.toJson());

    model.updateModel(json);

    QCOMPARE(model.port(), config.port);
    QCOMPARE(model.secret(), config.secret);
    QCOMPARE(model.publicHost(), config.publicHost);
    QCOMPARE(spy.count(), 1);
}

void TestMtProxyConfigModel::updateModelAppliesDefaults()
{
    MtProxyConfigModel model;

    MtProxyProtocolConfig config;

    QJsonObject json;
    json.insert(configKey::mtproxy, config.toJson());

    model.updateModel(json);

    QCOMPARE(model.port(), model.defaultPort());
    QCOMPARE(model.transportMode(), model.transportModeStandard());
    QCOMPARE(model.workersMode(), model.workersModeAuto());
    QCOMPARE(model.workers(), model.defaultWorkers());
}

void TestMtProxyConfigModel::getProtocolConfig()
{
    MtProxyConfigModel model;

    MtProxyProtocolConfig config;
    config.port = "443";
    config.secret = "0123456789abcdef0123456789abcdef";
    config.publicHost = "example.com";
    config.transportMode = protocols::mtProxy::transportModeFakeTLS;
    config.tlsDomain = "example.com";
    config.workers = "4";
    config.workersMode = protocols::mtProxy::workersModeManual;
    config.natEnabled = true;
    config.natInternalIp = "192.168.1.10";
    config.natExternalIp = "203.0.113.10";

    model.updateModel(DockerContainer::MtProxy, config);

    const MtProxyProtocolConfig result = model.getProtocolConfig();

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
}

void TestMtProxyConfigModel::getConfig()
{
    MtProxyConfigModel model;

    MtProxyProtocolConfig config;
    config.port = "443";
    config.secret = "0123456789abcdef0123456789abcdef";

    QJsonObject json;
    json.insert(configKey::mtproxy, config.toJson());

    model.updateModel(json);

    const QJsonObject result = model.getConfig();

    QVERIFY(result.contains(configKey::mtproxy));

    const auto restored = MtProxyProtocolConfig::fromJson(result.value(configKey::mtproxy).toObject());

    QCOMPARE(restored.port, config.port);
    QCOMPARE(restored.secret, config.secret);
}

void TestMtProxyConfigModel::validatePublicHost()
{
    MtProxyConfigModel model;

    QVERIFY(model.isValidPublicHost("example.com"));
    QVERIFY(model.isValidPublicHost("192.168.1.1"));
    QVERIFY(model.isValidPublicHost(""));

    QVERIFY(!model.isValidPublicHost("invalid host"));
    QVERIFY(!model.isValidPublicHost("999.999.999.999"));
    QVERIFY(!model.isValidPublicHost("12345"));
}

void TestMtProxyConfigModel::validateMtProxyTag()
{
    MtProxyConfigModel model;

    const QString validTag(model.mtProxyBotTagHexLength(), 'a');

    QVERIFY(model.isValidMtProxyTag(validTag));
    QVERIFY(model.isValidMtProxyTag(""));

    QVERIFY(!model.isValidMtProxyTag("invalid-tag"));
    QVERIFY(!model.isValidMtProxyTag("abc"));
}

void TestMtProxyConfigModel::validateFakeTlsDomain()
{
    MtProxyConfigModel model;

    QVERIFY(model.isValidFakeTlsDomain("example.com"));
    QVERIFY(model.isValidFakeTlsDomain(""));
    QVERIFY(!model.isValidFakeTlsDomain("192.168.1.1"));
    QVERIFY(!model.isValidFakeTlsDomain("invalid domain"));
}

void TestMtProxyConfigModel::validateOptionalIpv4()
{
    MtProxyConfigModel model;

    QVERIFY(model.isValidOptionalIpv4("192.168.1.1"));
    QVERIFY(model.isValidOptionalIpv4(""));
    QVERIFY(!model.isValidOptionalIpv4("999.999.999.999"));
    QVERIFY(!model.isValidOptionalIpv4("example.com"));
}

void TestMtProxyConfigModel::sanitizePortFieldText()
{
    MtProxyConfigModel model;

    QCOMPARE(model.sanitizePortFieldText("12a34"), QString("1234"));
    QCOMPARE(model.sanitizePortFieldText("123456"), QString("12345"));
}

void TestMtProxyConfigModel::sanitizePublicHostFieldText()
{
    MtProxyConfigModel model;

    QCOMPARE(model.sanitizePublicHostFieldText("exa mple.com!"), QString("example.com"));
}

void TestMtProxyConfigModel::sanitizeMtProxyTagFieldText()
{
    MtProxyConfigModel model;

    const QString tag(32, 'a');

    QCOMPARE(model.sanitizeMtProxyTagFieldText("0x" + tag), tag);
    QCOMPARE(model.sanitizeMtProxyTagFieldText("ab-cd"), QString("abcd"));
}

void TestMtProxyConfigModel::sanitizeOptionalIpv4FieldText()
{
    MtProxyConfigModel model;

    QCOMPARE(model.sanitizeOptionalIpv4FieldText("192a.168.1.1"), QString("192.168.1.1"));
}

void TestMtProxyConfigModel::normalizeFakeTlsDomainInput()
{
    MtProxyConfigModel model;

    QCOMPARE(model.normalizeFakeTlsDomainInput("https://www.example.com/path"), QString("example.com"));
    QCOMPARE(model.normalizeFakeTlsDomainInput("http://example.com:443"), QString("example.com"));
    QCOMPARE(model.normalizeFakeTlsDomainInput("example.com"), QString("example.com"));
}

void TestMtProxyConfigModel::sanitizeFakeTlsDomainFieldText()
{
    MtProxyConfigModel model;

    QCOMPARE(model.sanitizeFakeTlsDomainFieldText("https://example.com"), QString("example.com"));
    QCOMPARE(model.sanitizeFakeTlsDomainFieldText("example.com!"), QString("example.com"));
}

void TestMtProxyConfigModel::typingIncomplete()
{
    MtProxyConfigModel model;

    QVERIFY(model.isMtProxyTagTypingIncomplete("abc"));
    QVERIFY(!model.isMtProxyTagTypingIncomplete(QString(model.mtProxyBotTagHexLength(), 'a')));

    QVERIFY(model.isFakeTlsDomainTypingIncomplete("example"));
    QVERIFY(!model.isFakeTlsDomainTypingIncomplete("example.com"));

    QVERIFY(model.isPublicHostTypingIncomplete("192.168."));
    QVERIFY(!model.isPublicHostTypingIncomplete("example.com"));
}

void TestMtProxyConfigModel::defaultGetters()
{
    MtProxyConfigModel model;

    QCOMPARE(model.getTransportMode(), model.transportModeStandard());
    QCOMPARE(model.getTlsDomain(), model.defaultTlsDomain());
    QCOMPARE(model.getPublicHost(), QString());
}

QTEST_GUILESS_MAIN(TestMtProxyConfigModel)
#include "testMtProxyConfigModel.moc"
