#include <QSignalSpy>
#include <QtTest/QtTest>

#include "core/utils/constants/protocolConstants.h"
#include "ui/models/services/sftpConfigModel.h"

using namespace amnezia;

class TestSftpConfigModel : public QObject
{
    Q_OBJECT

private slots:
    void initialState();
    void setPort();
    void setUsername();
    void setPassword();
    void updateModel();
    void updateModelAppliesDefaultUsername();
    void updateModelPreservesValues();
    void getProtocolConfig();
};

void TestSftpConfigModel::initialState()
{
    SftpConfigModel model;

    QCOMPARE(model.port(), QString());
    QCOMPARE(model.username(), QString(protocols::sftp::defaultUserName));
    QCOMPARE(model.password(), QString());
}

void TestSftpConfigModel::setPort()
{
    SftpConfigModel model;
    QSignalSpy changedSpy(&model, &SftpConfigModel::changed);

    model.setPort("2222");

    QCOMPARE(model.port(), QString("2222"));
    QCOMPARE(changedSpy.count(), 1);

    model.setPort("2222");

    QCOMPARE(changedSpy.count(), 1);

    model.setPort("2022");

    QCOMPARE(model.port(), QString("2022"));
    QCOMPARE(changedSpy.count(), 2);
}

void TestSftpConfigModel::setUsername()
{
    SftpConfigModel model;
    QSignalSpy changedSpy(&model, &SftpConfigModel::changed);

    model.setUsername("testuser");

    QCOMPARE(model.username(), QString("testuser"));
    QCOMPARE(changedSpy.count(), 1);

    model.setUsername("testuser");

    QCOMPARE(changedSpy.count(), 1);

    model.setUsername("anotheruser");

    QCOMPARE(model.username(), QString("anotheruser"));
    QCOMPARE(changedSpy.count(), 2);
}

void TestSftpConfigModel::setPassword()
{
    SftpConfigModel model;
    QSignalSpy changedSpy(&model, &SftpConfigModel::changed);

    model.setPassword("testpassword");

    QCOMPARE(model.password(), QString("testpassword"));
    QCOMPARE(changedSpy.count(), 1);

    model.setPassword("testpassword");

    QCOMPARE(changedSpy.count(), 1);

    model.setPassword("newpassword");

    QCOMPARE(model.password(), QString("newpassword"));
    QCOMPARE(changedSpy.count(), 2);
}

void TestSftpConfigModel::updateModel()
{
    SftpConfigModel model;
    QSignalSpy changedSpy(&model, &SftpConfigModel::changed);

    SftpProtocolConfig config;
    config.port = "2222";
    config.userName = "sftpuser";
    config.password = "sftppassword";

    model.updateModel(DockerContainer::Sftp, config);

    QCOMPARE(model.port(), QString("2222"));
    QCOMPARE(model.username(), QString("sftpuser"));
    QCOMPARE(model.password(), QString("sftppassword"));

    QCOMPARE(changedSpy.count(), 1);
}

void TestSftpConfigModel::updateModelAppliesDefaultUsername()
{
    SftpConfigModel model;
    QSignalSpy changedSpy(&model, &SftpConfigModel::changed);

    SftpProtocolConfig config;
    config.port = "2222";
    config.userName.clear();
    config.password = "password";

    model.updateModel(DockerContainer::Sftp, config);

    QCOMPARE(model.username(), QString(protocols::sftp::defaultUserName));

    QCOMPARE(changedSpy.count(), 1);
}

void TestSftpConfigModel::updateModelPreservesValues()
{
    SftpConfigModel model;

    SftpProtocolConfig config;
    config.port = "2022";
    config.userName = "customuser";
    config.password = "custompassword";

    model.updateModel(DockerContainer::Sftp, config);

    const SftpProtocolConfig result = model.getProtocolConfig();

    QCOMPARE(result.port, config.port);
    QCOMPARE(result.userName, config.userName);
    QCOMPARE(result.password, config.password);
}

void TestSftpConfigModel::getProtocolConfig()
{
    SftpConfigModel model;

    model.setPort("2222");
    model.setUsername("testuser");
    model.setPassword("testpassword");

    const SftpProtocolConfig config = model.getProtocolConfig();

    QCOMPARE(config.port, QString("2222"));
    QCOMPARE(config.userName, QString("testuser"));
    QCOMPARE(config.password, QString("testpassword"));
}

QTEST_GUILESS_MAIN(TestSftpConfigModel)
#include "testSftpConfigModel.moc"
