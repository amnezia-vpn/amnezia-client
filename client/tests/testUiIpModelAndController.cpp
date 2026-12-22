#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUuid>
#include <QTest>

#include "utils/testCoreController.h"
#include "core/models/serverDescription.h"
#include "secureQSettings.h"
#include "vpnConnection.h"

using namespace amnezia;

class TestUiIpModelAndController : public QObject
{
    Q_OBJECT

private:
    TestCoreController *m_coreController;
    SecureQSettings *m_settings;

    QString normalizeHostname(const QString &hostname) const
    {
        QString normalized = hostname;
        normalized.replace("https://", "");
        normalized.replace("http://", "");
        normalized.replace("ftp://", "");
        normalized = normalized.split("/", Qt::SkipEmptyParts).first();
        return normalized;
    }

private slots:
    void initTestCase()
    {
        QString testOrg = "AmneziaVPN-Test-" + QUuid::createUuid().toString();
        m_settings = new SecureQSettings(testOrg, "amnezia-client", nullptr, false);

        auto vpnConnection = QSharedPointer<VpnConnection>::create(nullptr, nullptr);

        m_coreController = new TestCoreController(vpnConnection, m_settings, nullptr, this);
    }

    void cleanupTestCase()
    {
        m_settings->clearSettings();
        delete m_coreController;
        delete m_settings;
    }

    void init()
    {
        m_settings->clearSettings();
        if (m_coreController->m_serversModel) {
            m_coreController->m_serversModel->updateModel(QVector<ServerDescription>(), QString{});
        }
    }

    void testTextSiteFiles()
    {
        auto controller = m_coreController->m_ipSplitTunnelingController;
        auto ui = m_coreController->m_ipSplitTunnelingUiController;
        QSignalSpy errors(ui, &IpSplitTunnelingUiController::errorOccurred);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile input(dir.filePath("sites.TXT"));
        QVERIFY(input.open(QIODevice::WriteOnly));
        input.write("\xef\xbb\xbf 192.0.2.1\r\nexample.com\r\n *.Example.com \r\n\r\n*.example.com\r\n*.example.net");
        input.close();

        ui->setRouteMode(RouteMode::VpnOnlyForwardSites);
        ui->addSite("192.0.2.2");
        ui->importSites(input.fileName(), true);
        QCOMPARE(errors.size(), 1);
        QCOMPARE(controller->exportSitesToText(), QByteArray("192.0.2.2\n"));
        ui->removeSites();

        ui->setRouteMode(RouteMode::VpnAllExceptSites);
        ui->addSite("192.0.2.2");
        ui->importSites(input.fileName(), false);
        QCOMPARE(controller->getCurrentSites().size(), 5);
        ui->importSites(input.fileName(), true);
        QCOMPARE(errors.size(), 1);
        controller->setRouteMode(RouteMode::VpnAllExceptSites);
        QCOMPARE(controller->getCurrentSites().size(), 4);
        QFile output(dir.filePath("export.txt"));
        ui->exportSites(output.fileName());
        QVERIFY(output.open(QIODevice::ReadOnly));
        const auto text = output.readAll();
        QCOMPARE(text, QByteArray("192.0.2.1\nexample.com\n*.example.com\n*.example.net\n"));
        output.close();
        ui->removeSites();
        ui->importSites(output.fileName(), true);
        QCOMPARE(controller->exportSitesToText(), text);
        QCOMPARE(errors.size(), 1);

        QString error;
        for (const auto &bad : { "\n ", "example.org\nbad*.example.org", "not a domain.org", "*.example.org/path",
                                 "999.999.999.999", "example.org..", "192.0.2.1/99", "example.org\n*.bad*.com" }) {
            QVERIFY(!controller->importSitesFromText(bad, true, error));
            QVERIFY(!error.isEmpty());
            QCOMPARE(controller->exportSitesToText(), text);
        }
        QVERIFY(controller->importSitesFromText("z.test1\n192.0.2.0/24\nA.example", true, error));
        QVERIFY(error.isEmpty());
        QCOMPARE(controller->exportSitesToText(), QByteArray("192.0.2.0/24\na.example\nz.test1\n"));
        ui->removeSites();
        ui->setRouteMode(RouteMode::VpnOnlyForwardSites);
    }

    void testMergeAndSortSites()
    {
        auto controller = m_coreController->m_ipSplitTunnelingController;
        const auto mode = RouteMode::VpnAllExceptSites;
        auto settings = m_coreController->m_appSettingsRepository;
        settings->addVpnSite(mode, "Example.org", { "192.0.2.3" });
        settings->addVpnSite(mode, "example.ORG.", { "192.0.2.4" });
        settings->addVpnSite(mode, "*.EXAMPLE.org");
        controller->setRouteMode(mode);
        controller->addSite("z.example.org");
        const auto input =
                QByteArray("example.ORG\n*.example.org\n192.0.2.1\nEXAMPLE.org.\n*.a.example.org\n192.0.2.1\n");
        const auto expected = QByteArray("192.0.2.1\n*.a.example.org\nexample.org\n*.example.org\nz.example.org\n");
        QString error;
        for (int i = 0; i < 2; ++i) {
            QVERIFY(controller->importSitesFromText(input, false, error));
            QVERIFY(!error.isEmpty());
            QCOMPARE(controller->exportSitesToText(), expected);
            controller->setRouteMode(mode);
            QCOMPARE(controller->exportSitesToText(), expected);
            QCOMPARE(settings->vpnSites(mode).size(), 5);
            QCOMPARE(controller->getCurrentSites().at(2).second, QStringList({ "192.0.2.3", "192.0.2.4" }));
        }
        QVERIFY(controller->importSitesFromJson(
                R"([{"hostname":"Example.Org","ip":"192.0.2.4"},{"hostname":"example.org","ip":"192.0.2.5"}])", false,
                error));
        QCOMPARE(controller->exportSitesToText(), expected);
        QCOMPARE(controller->getCurrentSites().at(2).second, QStringList({ "192.0.2.3", "192.0.2.4", "192.0.2.5" }));
        controller->removeSites();
        controller->setRouteMode(RouteMode::VpnOnlyForwardSites);
    }

    void testRolesAndSignals()
    {
        QSignalSpy finishedSpy(m_coreController->m_ipSplitTunnelingUiController, &IpSplitTunnelingUiController::finished);
        QSignalSpy errorOccurredSpy(m_coreController->m_ipSplitTunnelingUiController, &IpSplitTunnelingUiController::errorOccurred);
        QSignalSpy isSplitTunnelingChangedSpy(m_coreController->m_ipSplitTunnelingUiController, &IpSplitTunnelingUiController::isSplitTunnelingEnabledChanged);

        m_coreController->m_ipSplitTunnelingUiController->toggleSplitTunneling(true);
        QVERIFY2(isSplitTunnelingChangedSpy.count() == 1, "isSplitTunnelingChangedSpy signal should be emitted");
        QVERIFY2(m_coreController->m_ipSplitTunnelingUiController->isSplitTunnelingEnabled() == true, "ipSplitTunneling should be enabled");

        m_coreController->m_ipSplitTunnelingUiController->toggleSplitTunneling(false);
        QVERIFY2(isSplitTunnelingChangedSpy.count() == 2, "isSplitTunnelingChangedSpy signal should be emitted 2nd time");
        QVERIFY2(m_coreController->m_ipSplitTunnelingUiController->isSplitTunnelingEnabled() == false, "ipSplitTunneling should be disabled");

        QString site = "2ip.io";

        m_coreController->m_ipSplitTunnelingUiController->addSite(site);
        m_coreController->m_ipSplitTunnelingUiController->addSite("whatismyipaddress.com");
        m_coreController->m_ipSplitTunnelingUiController->updateModel();
        QVERIFY2(finishedSpy.count() == 2, "finished signal should be emitted 2 times");
        QVERIFY2(m_coreController->m_ipSplitTunnelingModel->rowCount() == 2, "IpSplitTunnelingModel should have 2 rows");

        QModelIndex siteModelIndex = m_coreController->m_ipSplitTunnelingModel->index(0, 0);
        QVERIFY2(siteModelIndex.isValid(), "Ip model index should be valid");

        auto siteUrl = m_coreController->m_ipSplitTunnelingModel->data(siteModelIndex, IpSplitTunnelingModel::UrlRole);
        QCOMPARE(siteUrl, normalizeHostname(site));

        auto siteIp = m_coreController->m_ipSplitTunnelingModel->data(siteModelIndex, IpSplitTunnelingModel::IpRole);
        QVERIFY2(siteIp.isNull() == false, "Ip should not be empty");

        m_coreController->m_ipSplitTunnelingUiController->removeSite(0);
        m_coreController->m_ipSplitTunnelingUiController->updateModel();
        QVERIFY2(finishedSpy.count() == 3, "finished signal should be emitted");
        QVERIFY2(m_coreController->m_ipSplitTunnelingModel->rowCount() == 1, "IpSplitTunnelingModel should have 1 row");

        QTemporaryDir tempDir;
        QVERIFY2(tempDir.isValid(), "Temporary directory should be created");

        const QString sitesFile = tempDir.filePath(QStringLiteral("sites.json"));
        {
            QFile file(sitesFile);
            QVERIFY2(file.open(QIODevice::WriteOnly), "Sites import file should be writable");
            file.write(R"([
                {"hostname": "example.com", "ip": "93.184.216.34"},
                {"hostname": "test.org", "ip": "1.2.3.4"}
            ])");
        }

        m_coreController->m_ipSplitTunnelingUiController->importSites(sitesFile, true);
        m_coreController->m_ipSplitTunnelingUiController->updateModel();
        QVERIFY2(errorOccurredSpy.count() == 0, "errorOccurred signal should not be emitted");
        QVERIFY2(finishedSpy.count() == 4, "finished signal should be emitted");
        QVERIFY2(m_coreController->m_ipSplitTunnelingModel->rowCount() > 1, "IpSplitTunnelingModel should have more than 1 row");

        const QString exportFile = tempDir.filePath(QStringLiteral("test_ips_export.json"));
        m_coreController->m_ipSplitTunnelingUiController->exportSites(exportFile);
        QVERIFY2(finishedSpy.count() == 5, "finished signal should be emitted");

        m_coreController->m_ipSplitTunnelingUiController->removeSites();
        m_coreController->m_ipSplitTunnelingUiController->updateModel();
        QVERIFY2(finishedSpy.count() == 6, "finished signal should be emitted");
        QVERIFY2(m_coreController->m_ipSplitTunnelingModel->rowCount() == 0, "IpSplitTunnelingModel should have 0 rows");
    }
};

QTEST_MAIN(TestUiIpModelAndController)
#include "testUiIpModelAndController.moc"
