#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTest>
#include <QUuid>

#include <algorithm>

#include "core/controllers/ipSplitTunnelingController.h"
#include "core/controllers/siteListSubscriptionController.h"
#include "core/repositories/secureAppSettingsRepository.h"

namespace
{
    const QString source = "https://example.org/subnets.json";
    const auto direct = RouteMode::VpnAllExceptSites;
    const auto viaVpn = RouteMode::VpnOnlyForwardSites;
    const QByteArray valid = R"([{"hostname":"192.0.2.0/24","ip":"","ips":[]},{"hostname":"203.0.113.1"}])";

    class ListReply : public QNetworkReply
    {
    public:
        ListReply(const QNetworkRequest &request, QObject *parent) : QNetworkReply(parent)
        {
            setRequest(request);
            setUrl(request.url());
            setOpenMode(QIODevice::ReadOnly);
        }

        void respond(int status, const QByteArray &data)
        {
            setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
            setRawHeader("ETag", "\"v1\"");
            m_data = data;
            emit readyRead();
            if (!isFinished()) {
                setFinished(true);
                emit finished();
            }
        }

        void abort() override
        {
            setError(OperationCanceledError, "Canceled");
            setFinished(true);
            emit finished();
        }

        qint64 bytesAvailable() const override
        {
            return m_data.size() + QNetworkReply::bytesAvailable();
        }

    private:
        qint64 readData(char *data, qint64 maxSize) override
        {
            const auto size = qMin<qint64>(m_data.size(), maxSize);
            if (size <= 0) {
                return -1;
            }
            std::copy_n(m_data.cbegin(), size, data);
            m_data.remove(0, size);
            return size;
        }

        QByteArray m_data;
    };

    class ListNetwork : public QNetworkAccessManager
    {
    public:
        ListReply *reply = nullptr;
        int requests = 0;

        QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *) override
        {
            ++requests;
            reply = new ListReply(request, this);
            return reply;
        }
    };
}

class TestSiteListSubscription : public QObject
{
    Q_OBJECT

    SecureQSettings storage { "Amnezia-Test-" + QUuid::createUuid().toString(), "subscription", nullptr, false };
    SecureAppSettingsRepository settings { &storage };

private slots:
    void init()
    {
        settings.setRouteMode(direct);
        settings.setSitesSplitTunnelingEnabled(true);
    }

    void cleanup()
    {
        storage.clearSettings();
    }

    void previewAndRemove()
    {
        ListNetwork network;
        SiteListSubscriptionController controller(&settings, this, &network);
        settings.addVpnSite(direct, "192.0.2.0/24");
        settings.addVpnSite(direct, "198.51.100.1");
        const auto personal = settings.manualVpnSites(direct);
        controller.refresh("https://github.com/owner/repo/blob/main/list.json");
        QCOMPARE(network.reply->url(), QUrl("https://raw.githubusercontent.com/owner/repo/main/list.json"));
        network.reply->respond(200, valid);
        QCOMPARE(controller.status()["count"].toInt(), 2);
        QCOMPARE(settings.vpnSites(direct), personal);
        controller.discard();
        QVERIFY(settings.siteSubscription(direct).isEmpty());

        controller.refresh(source);
        network.reply->respond(200, valid);
        controller.confirm();
        QCOMPARE(settings.vpnSites(direct).size(), 3);
        QCOMPARE(settings.manualVpnSites(direct), personal);
        QVERIFY(!controller.status()["automatic"].toBool());
        QVERIFY(!settings.backupAppConfig().contains("example.org"));
        controller.setAutomatic(true);
        controller.refresh(source);
        QCOMPARE(network.reply->request().rawHeader("If-None-Match"), QByteArray("\"v1\""));
        network.reply->respond(304, { });
        QCOMPARE(settings.vpnSites(direct).size(), 3);
        controller.refresh(source);
        network.reply->respond(200, R"([{"hostname":"198.51.100.2"}])");
        QVERIFY(!controller.status()["preview"].toString().isEmpty());
        QCOMPARE(settings.vpnSites(direct).size(), 3);
        controller.confirm();
        QVERIFY(!settings.vpnSites(direct).contains("203.0.113.1"));
        QVERIFY(settings.vpnSites(direct).contains("192.0.2.0/24"));
        QVERIFY(settings.vpnSites(direct).contains("198.51.100.2"));
        controller.unsubscribe();
        QCOMPARE(settings.vpnSites(direct), personal);
    }

    void automaticUpdatesRequireConsent()
    {
        ListNetwork network;
        const QJsonObject imported { { "url", source }, { "automatic", true } };
        const QJsonObject backup { { "Conf/siteSubscription/ExceptSites", imported } };
        QVERIFY(settings.restoreAppConfig(QJsonDocument(backup).toJson()));
        QVERIFY(settings.siteSubscription(direct).isEmpty());

        {
            SiteListSubscriptionController controller(&settings, this, &network);
            controller.checkForUpdates();
            QCOMPARE(network.requests, 0);
            controller.refresh(source);
            network.reply->respond(200, valid);
            controller.confirm();
        }
        auto saved = settings.siteSubscription(direct);
        saved.insert("checked", QDateTime::currentDateTimeUtc().addDays(-2));
        settings.setSiteSubscription(direct, saved);
        SiteListSubscriptionController restarted(&settings, this, &network);
        restarted.checkForUpdates();
        QCOMPARE(network.requests, 1);
        restarted.setAutomatic(true);
        QCOMPARE(network.requests, 2);
        restarted.unsubscribe();
        QVERIFY(network.reply->isFinished());
        QVERIFY(settings.siteSubscription(direct).isEmpty());
    }

    void equivalentHostRules()
    {
        ListNetwork network;
        SiteListSubscriptionController controller(&settings, this, &network);
        settings.addVpnSite(direct, "203.0.113.1/32");
        controller.refresh(source);
        network.reply->respond(200, R"([{"hostname":"203.0.113.1/32"},{"hostname":"203.0.113.1"}])");
        controller.confirm();
        QCOMPARE(controller.status()["count"].toInt(), 1);
        QCOMPARE(settings.vpnSites(direct).size(), 1);
        settings.removeAllVpnSites(direct);
        QVERIFY(settings.vpnSites(direct).contains("203.0.113.1"));
    }

    void matchesManualImport()
    {
        const QByteArray list = R"([{"hostname":"192.0.2.0/24","ip":""},{"hostname":"203.0.113.1/32","ips":[]}])";
        IpSplitTunnelingController editor(&settings);
        QString error;
        ListNetwork network;
        SiteListSubscriptionController controller(&settings, this, &network);
        for (auto mode : { direct, viaVpn }) {
            editor.setRouteMode(mode);
            QVERIFY(editor.importSitesFromJson(list, true, error));
            const auto imported = settings.vpnSites(mode);
            QCOMPARE(imported.size(), 2);
            QVERIFY(imported.contains("203.0.113.1/32"));
            editor.removeSites();
            controller.refresh(source);
            network.reply->respond(200, list);
            QVERIFY(settings.vpnSites(mode).isEmpty());
            controller.confirm();
            QCOMPARE(settings.vpnSites(mode), imported);
            controller.unsubscribe();
            QVERIFY(settings.vpnSites(mode).isEmpty());
        }
    }

    void manualEditsStaySeparate()
    {
        ListNetwork network;
        SiteListSubscriptionController controller(&settings, this, &network);
        controller.refresh(source);
        network.reply->respond(200, R"([{"hostname":"203.0.113.1/32"},{"hostname":"192.0.2.0/24"}])");
        controller.confirm();

        IpSplitTunnelingController editor(&settings);
        QVERIFY(editor.getCurrentSites().isEmpty());
        QVERIFY(editor.addSite("203.0.113.1"));
        QCOMPARE(settings.vpnSites(direct).size(), 2);
        QVERIFY(settings.vpnSites(direct).contains("203.0.113.1"));
        QVERIFY(editor.removeSite("203.0.113.1"));
        QVERIFY(settings.vpnSites(direct).contains("203.0.113.1/32"));
        QString error;
        QVERIFY(editor.importSitesFromJson(R"([{"hostname":"example.org","ip":"198.51.100.1"}])", true, error));
        QVERIFY(editor.importSitesFromJson(R"([{"hostname":"192.0.2.0/24"}])", false, error));
        const auto personal = settings.manualVpnSites(direct);
        QCOMPARE(personal.size(), 2);
        QCOMPARE(settings.vpnSites(direct).size(), 3);
        QVERIFY(!editor.exportSitesToJson().contains("203.0.113.1"));
        controller.unsubscribe();
        QCOMPARE(settings.vpnSites(direct), personal);
        QCOMPARE(settings.vpnSites(direct).value("example.org").toStringList(), QStringList { "198.51.100.1" });
    }

    void invalidResponseKeepsLastList()
    {
        ListNetwork network;
        SiteListSubscriptionController controller(&settings, this, &network);
        controller.refresh("http://example.org/list.json");
        controller.refresh("https://user:secret@example.org/list.json");
        controller.refresh("file:///list.json");
        QCOMPARE(network.requests, 0);
        controller.refresh(source);
        network.reply->respond(200, valid);
        controller.confirm();
        const auto before = settings.siteSubscription(direct);
        const QList<QByteArray> invalid { "[",
                                          "[]",
                                          "{}",
                                          "[{}]",
                                          R"([{"hostname":"192.0.2.1"},{}])",
                                          R"([{"hostname":"192.0.2.0/33"}])",
                                          R"([{"hostname":"192.0.2.1/24"}])",
                                          R"([{"hostname":"example.org"}])",
                                          R"([{"hostname":"2001:db8::/32"}])",
                                          R"([{"hostname":"0.0.0.0/0"}])",
                                          R"([{"hostname":"0.0.0.0/1"},{"hostname":"128.0.0.0/1"}])",
                                          QByteArray(4 * 1024 * 1024 + 1, ' ') };
        for (const auto &body : invalid) {
            controller.refresh(source);
            network.reply->respond(200, body);
            QVERIFY(!controller.status()["error"].toString().isEmpty());
            QCOMPARE(settings.siteSubscription(direct), before);
            QVERIFY(controller.status()["preview"].toString().isEmpty());
        }
        controller.refresh(source);
        network.reply->respond(503, valid);
        QCOMPARE(settings.siteSubscription(direct), before);
    }

    void switchingModeAndClearingCancelDownloads()
    {
        ListNetwork network;
        SiteListSubscriptionController controller(&settings, this, &network);
        controller.refresh(source);
        settings.setRouteMode(viaVpn);
        QVERIFY(network.reply->isFinished());
        QVERIFY(!controller.status()["busy"].toBool());
        controller.refresh(source);
        network.reply->respond(200, valid);
        controller.confirm();
        QCOMPARE(settings.vpnSites(viaVpn).size(), 2);
        settings.setRouteMode(direct);
        QVERIFY(controller.status()["url"].toString().isEmpty());
        QVERIFY(settings.vpnSites(direct).isEmpty());
        controller.refresh(source);
        settings.clearSettings();
        QVERIFY(network.reply->isFinished());
        QVERIFY(settings.siteSubscription(viaVpn).isEmpty());
        QVERIFY(settings.siteSubscription(direct).isEmpty());
    }

    void updateAfterRestart()
    {
        ListNetwork network;
        const QString release = "https://github.com/owner/repo/releases/download/latest/list.json";
        {
            SiteListSubscriptionController controller(&settings, this, &network);
            controller.refresh(release);
            QCOMPARE(network.reply->url(), QUrl(release));
            network.reply->respond(200, valid);
            controller.confirm();
            controller.setAutomatic(true);
        }
        auto saved = settings.siteSubscription(direct);
        saved.insert("checked", QDateTime::currentDateTimeUtc().addDays(-2));
        settings.setSiteSubscription(direct, saved);
        SiteListSubscriptionController restarted(&settings, this, &network);
        QTRY_COMPARE(network.requests, 2);
        settings.setSitesSplitTunnelingEnabled(false);
        network.reply->respond(304, { });
        QCOMPARE(settings.siteSubscription(direct), saved);
        settings.setSitesSplitTunnelingEnabled(true);
        QCOMPARE(network.requests, 3);
        network.reply->respond(304, { });
        QVERIFY(settings.siteSubscription(direct)["checked"].toDateTime() > saved["checked"].toDateTime());
        QCOMPARE(settings.vpnSites(direct).size(), 2);
    }

    void dailyUpdate()
    {
        ListNetwork network;
        QStringList prefixes;
        for (int i = 1; i <= 10; ++i) {
            prefixes.append("192.0.2." + QString::number(i));
        }
        settings.setSiteSubscription(direct,
                                     { { "url", source },
                                       { "prefixes", prefixes },
                                       { "automatic", true },
                                       { "checked", QDateTime::currentDateTimeUtc().addDays(-2) } });
        settings.setSitesSplitTunnelingEnabled(false);
        SiteListSubscriptionController controller(&settings, this, &network);
        controller.checkForUpdates();
        QCOMPARE(network.requests, 0);
        settings.setSitesSplitTunnelingEnabled(true);
        QCOMPARE(network.requests, 1);
        network.reply->respond(200, valid);
        QVERIFY(!controller.status()["error"].toString().isEmpty());
        QCOMPARE(settings.vpnSites(direct).size(), 10);

        QJsonArray update;
        for (int i = 2; i <= 11; ++i) {
            update.append(QJsonObject { { "hostname", "192.0.2." + QString::number(i) } });
        }
        controller.checkForUpdates();
        network.reply->respond(200, QJsonDocument(update).toJson());
        QVERIFY(!settings.vpnSites(direct).contains("192.0.2.1"));
        QVERIFY(settings.vpnSites(direct).contains("192.0.2.11"));
        QCOMPARE(controller.status()["added"].toInt(), 1);
        QCOMPARE(controller.status()["removed"].toInt(), 1);
        controller.checkForUpdates();
        QCOMPARE(network.requests, 2);
        SiteListSubscriptionController restarted(&settings, this, &network);
        restarted.checkForUpdates();
        QCOMPARE(network.requests, 2);
        QVERIFY(restarted.status()["automatic"].toBool());
    }
};

QTEST_GUILESS_MAIN(TestSiteListSubscription)
#include "testSiteListSubscription.moc"
