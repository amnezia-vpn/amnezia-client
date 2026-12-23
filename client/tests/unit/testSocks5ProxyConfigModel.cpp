#include <QSignalSpy>
#include <QtTest/QtTest>

#include "ui/models/services/socks5ProxyConfigModel.h"

using namespace amnezia;

class TestSocks5ProxyConfigModel : public QObject
{
    Q_OBJECT

private slots:
    void initialState();

    void setPort();
    void setUsername();
    void setPassword();

    void updateModel();
    void updateModelEmitsChanged();
    void updateModelReplacesPreviousValues();

    void getProtocolConfig();
    void getProtocolConfigAfterPropertyChanges();
};

void TestSocks5ProxyConfigModel::initialState()
{
    Socks5ProxyConfigModel model;

    QCOMPARE(model.port(), QString());
    QCOMPARE(model.username(), QString());
    QCOMPARE(model.password(), QString());
}

void TestSocks5ProxyConfigModel::setPort()
{
    Socks5ProxyConfigModel model;
    QSignalSpy changedSpy(&model, &Socks5ProxyConfigModel::changed);

    model.setPort("1080");

    QCOMPARE(model.port(), QString("1080"));
    QCOMPARE(changedSpy.count(), 1);

    model.setPort("1080");

    QCOMPARE(changedSpy.count(), 1);

    model.setPort("8080");

    QCOMPARE(model.port(), QString("8080"));
    QCOMPARE(changedSpy.count(), 2);
}

void TestSocks5ProxyConfigModel::setUsername()
{
    Socks5ProxyConfigModel model;
    QSignalSpy changedSpy(&model, &Socks5ProxyConfigModel::changed);

    model.setUsername("testuser");

    QCOMPARE(model.username(), QString("testuser"));
    QCOMPARE(changedSpy.count(), 1);

    model.setUsername("testuser");

    QCOMPARE(changedSpy.count(), 1);

    model.setUsername("anotheruser");

    QCOMPARE(model.username(), QString("anotheruser"));
    QCOMPARE(changedSpy.count(), 2);
}

void TestSocks5ProxyConfigModel::setPassword()
{
    Socks5ProxyConfigModel model;
    QSignalSpy changedSpy(&model, &Socks5ProxyConfigModel::changed);

    model.setPassword("testpassword");

    QCOMPARE(model.password(), QString("testpassword"));
    QCOMPARE(changedSpy.count(), 1);

    model.setPassword("testpassword");

    QCOMPARE(changedSpy.count(), 1);

    model.setPassword("newpassword");

    QCOMPARE(model.password(), QString("newpassword"));
    QCOMPARE(changedSpy.count(), 2);
}

void TestSocks5ProxyConfigModel::updateModel()
{
    Socks5ProxyConfigModel model;
    QSignalSpy changedSpy(&model, &Socks5ProxyConfigModel::changed);

    Socks5ProxyProtocolConfig config;
    config.port = "1080";
    config.userName = "proxyuser";
    config.password = "proxypassword";

    model.updateModel(DockerContainer::Socks5Proxy, config);

    QCOMPARE(model.port(), config.port);
    QCOMPARE(model.username(), config.userName);
    QCOMPARE(model.password(), config.password);

    QCOMPARE(changedSpy.count(), 1);
}

void TestSocks5ProxyConfigModel::updateModelEmitsChanged()
{
    Socks5ProxyConfigModel model;
    QSignalSpy changedSpy(&model, &Socks5ProxyConfigModel::changed);

    Socks5ProxyProtocolConfig config;
    config.port = "1080";
    config.userName = "proxyuser";
    config.password = "proxypassword";

    model.updateModel(DockerContainer::Socks5Proxy, config);
    model.updateModel(DockerContainer::Socks5Proxy, config);

    // updateModel() emits changed() on every call,
    // even if the configuration has not changed.
    QCOMPARE(changedSpy.count(), 2);
}

void TestSocks5ProxyConfigModel::updateModelReplacesPreviousValues()
{
    Socks5ProxyConfigModel model;

    Socks5ProxyProtocolConfig firstConfig;
    firstConfig.port = "1080";
    firstConfig.userName = "firstuser";
    firstConfig.password = "firstpassword";

    model.updateModel(DockerContainer::Socks5Proxy, firstConfig);

    Socks5ProxyProtocolConfig secondConfig;
    secondConfig.port = "8080";
    secondConfig.userName = "seconduser";
    secondConfig.password = "secondpassword";

    model.updateModel(DockerContainer::Socks5Proxy, secondConfig);

    QCOMPARE(model.port(), secondConfig.port);
    QCOMPARE(model.username(), secondConfig.userName);
    QCOMPARE(model.password(), secondConfig.password);
}

void TestSocks5ProxyConfigModel::getProtocolConfig()
{
    Socks5ProxyConfigModel model;

    Socks5ProxyProtocolConfig config;
    config.port = "1080";
    config.userName = "proxyuser";
    config.password = "proxypassword";

    model.updateModel(DockerContainer::Socks5Proxy, config);

    const Socks5ProxyProtocolConfig result = model.getProtocolConfig();

    QCOMPARE(result.port, config.port);
    QCOMPARE(result.userName, config.userName);
    QCOMPARE(result.password, config.password);
}

void TestSocks5ProxyConfigModel::getProtocolConfigAfterPropertyChanges()
{
    Socks5ProxyConfigModel model;

    model.setPort("1080");
    model.setUsername("proxyuser");
    model.setPassword("proxypassword");

    const Socks5ProxyProtocolConfig result = model.getProtocolConfig();

    QCOMPARE(result.port, QString("1080"));
    QCOMPARE(result.userName, QString("proxyuser"));
    QCOMPARE(result.password, QString("proxypassword"));
}

QTEST_GUILESS_MAIN(TestSocks5ProxyConfigModel)
#include "testSocks5ProxyConfigModel.moc"
