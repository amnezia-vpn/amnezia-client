#include <QSignalSpy>
#include <QtTest/QtTest>

#include "ui/models/services/torConfigModel.h"

using namespace amnezia;

class TestTorConfigModel : public QObject
{
    Q_OBJECT

private slots:
    void initialState();
    void setSite();
    void updateModel();
    void updateModelEmitsChanged();
    void getProtocolConfig();
    void getProtocolConfigAfterSiteChange();
};

void TestTorConfigModel::initialState()
{
    TorConfigModel model;

    QCOMPARE(model.site(), QString());
}

void TestTorConfigModel::setSite()
{
    TorConfigModel model;
    QSignalSpy changedSpy(&model, &TorConfigModel::changed);

    model.setSite("example.onion");

    QCOMPARE(model.site(), QString("example.onion"));
    QCOMPARE(changedSpy.count(), 1);

    model.setSite("example.onion");

    QCOMPARE(changedSpy.count(), 1);

    model.setSite("another.onion");

    QCOMPARE(model.site(), QString("another.onion"));
    QCOMPARE(changedSpy.count(), 2);
}

void TestTorConfigModel::updateModel()
{
    TorConfigModel model;
    QSignalSpy changedSpy(&model, &TorConfigModel::changed);

    TorProtocolConfig config;
    config.serverConfig.site = "example.onion";

    model.updateModel(DockerContainer::TorWebSite, config);

    QCOMPARE(model.site(), QString("example.onion"));
    QCOMPARE(changedSpy.count(), 1);
}

void TestTorConfigModel::updateModelEmitsChanged()
{
    TorConfigModel model;
    QSignalSpy changedSpy(&model, &TorConfigModel::changed);

    TorProtocolConfig config;
    config.serverConfig.site = "example.onion";

    model.updateModel(DockerContainer::TorWebSite, config);
    model.updateModel(DockerContainer::TorWebSite, config);

    QCOMPARE(changedSpy.count(), 2);
}

void TestTorConfigModel::getProtocolConfig()
{
    TorConfigModel model;

    TorProtocolConfig config;
    config.serverConfig.site = "example.onion";

    model.updateModel(DockerContainer::TorWebSite, config);

    const TorProtocolConfig result = model.getProtocolConfig();

    QCOMPARE(result.serverConfig.site, QString("example.onion"));
}

void TestTorConfigModel::getProtocolConfigAfterSiteChange()
{
    TorConfigModel model;

    TorProtocolConfig config;
    config.serverConfig.site = "example.onion";

    model.updateModel(DockerContainer::TorWebSite, config);
    model.setSite("updated.onion");

    const TorProtocolConfig result = model.getProtocolConfig();

    QCOMPARE(result.serverConfig.site, QString("updated.onion"));
}

QTEST_GUILESS_MAIN(TestTorConfigModel)
#include "testTorConfigModel.moc"
