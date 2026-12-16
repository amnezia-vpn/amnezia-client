#include <QTest>

#include "core/controllers/selfhosted/backupController.h"
#include "core/installers/installerBase.h"
#include "core/protocols/protocolUtils.h"
#include "core/utils/containers/containerUtils.h"
#include "core/utils/selfhosted/backupRestorePlan.h"

using namespace amnezia;
using namespace amnezia::backupRestore;

namespace
{
    const ContainerEndpoint awg2 { DockerContainer::Awg2, 51820, TransportProto::Udp };
    const ContainerEndpoint xray { DockerContainer::Xray, 443, TransportProto::Tcp };
    const ContainerEndpoint wg { DockerContainer::WireGuard, 51821, TransportProto::Udp };
    const ContainerEndpoint dns { DockerContainer::Dns, 53, TransportProto::Udp };
    const ContainerEndpoint sftp { DockerContainer::Sftp, 2222, TransportProto::Tcp,
                                   { { "user", "user" }, { "password", "p w%1=x" } } };
} // namespace

class TestBackupRestorePlan : public QObject
{
    Q_OBJECT

private slots:
    void isBackupableFiltersDeprecated()
    {
        for (DockerContainer service : { DockerContainer::Dns, DockerContainer::Sftp, DockerContainer::Socks5Proxy,
                                         DockerContainer::MtProxy, DockerContainer::Telemt, DockerContainer::TProxy,
                                         DockerContainer::TorWebSite }) {
            QVERIFY(isBackupable(service));
        }
        QVERIFY(isBackupable(DockerContainer::Awg2));
        QVERIFY(isBackupable(DockerContainer::Xray));
        QVERIFY(!isBackupable(DockerContainer::Awg));
        QVERIFY(!isBackupable(DockerContainer::Cloak));
        QVERIFY(!isBackupable(DockerContainer::ShadowSocks));
        QVERIFY(!isBackupable(DockerContainer::None));
    }

    void dataPathsPerContainer()
    {
        QCOMPARE(dataPaths(DockerContainer::Awg2), (QStringList { "/opt/amnezia" }));
        QCOMPARE(dataPaths(DockerContainer::Socks5Proxy), (QStringList { "/usr/local/3proxy/conf" }));
        QCOMPARE(dataPaths(DockerContainer::Telemt), (QStringList { "/opt/amnezia", "/data" }));
        QCOMPARE(dataPaths(DockerContainer::MtProxy), (QStringList { "/opt/amnezia", "/data" }));
        QCOMPARE(dataPaths(DockerContainer::TProxy), (QStringList { "/opt/amnezia", "/data" }));
        QCOMPARE(dataPaths(DockerContainer::TorWebSite), (QStringList { "/var/lib/tor/hidden_service" }));
        QVERIFY(dataPaths(DockerContainer::Sftp).isEmpty());
        QVERIFY(dataPaths(DockerContainer::Dns).isEmpty());
    }

    void manifestKeepsInstallSettings()
    {
        const QString text = manifestText({ sftp });
        QCOMPARE(text, QStringLiteral("amnezia-sftp 2222 tcp password=p%20w%251%3Dx user=user\n"));
        const ServerSnapshot snapshot = parseSnapshot("[MANIFEST] " + text);
        QCOMPARE(snapshot.archive, (QList<ContainerEndpoint> { sftp }));
    }

    void manifestFieldWithoutEqualsIsIgnored()
    {
        const ServerSnapshot snapshot = parseSnapshot("[MANIFEST] amnezia-sftp 2222 tcp junk user=user\n");
        QCOMPARE(snapshot.archive.first().installSettings, (QMap<QString, QString> { { "user", "user" } }));
    }

    void installSettingsRoundTripThroughConfig()
    {
        InstallerBase installer;
        ContainerConfig source = installer.createBaseConfig(DockerContainer::TProxy, 443, TransportProto::Tcp);
        source.getTProxyProtocolConfig()->httpPort = "8080";
        source.getTProxyProtocolConfig()->hostname = "proxy.example.org";
        source.getTProxyProtocolConfig()->acmeEmail = "admin@example.org";

        const ContainerEndpoint endpoint { DockerContainer::TProxy, 443, TransportProto::Tcp,
                                           installSettings(DockerContainer::TProxy, source) };
        QCOMPARE(endpoint.installSettings.keys(), (QStringList { "email", "hostname", "http_port" }));

        ContainerConfig target = installer.createBaseConfig(DockerContainer::TProxy, 443, TransportProto::Tcp);
        applyInstallSettings(endpoint, target);
        QCOMPARE(target.getTProxyProtocolConfig()->httpPort, QStringLiteral("8080"));
        QCOMPARE(target.getTProxyProtocolConfig()->hostname, QStringLiteral("proxy.example.org"));
        QCOMPARE(target.getTProxyProtocolConfig()->acmeEmail, QStringLiteral("admin@example.org"));
    }

    void sftpSettingsAreAppliedToConfig()
    {
        InstallerBase installer;
        ContainerConfig config = installer.createBaseConfig(DockerContainer::Sftp, 2222, TransportProto::Tcp);
        applyInstallSettings(sftp, config);
        QCOMPARE(config.getSftpProtocolConfig()->userName, QStringLiteral("user"));
        QCOMPARE(config.getSftpProtocolConfig()->password, QStringLiteral("p w%1=x"));
        QCOMPARE(installSettings(DockerContainer::Sftp, config), sftp.installSettings);
    }

    void tProxyWithoutHostnameIsNotInstallable()
    {
        QVERIFY(!isInstallable({ DockerContainer::TProxy, 443, TransportProto::Tcp, { { "email", "a@example.org" } } }));
        QVERIFY(isInstallable({ DockerContainer::TProxy, 443, TransportProto::Tcp,
                                { { "email", "a@example.org" }, { "hostname", "proxy.example.org" } } }));
        QVERIFY(isInstallable(dns));
    }

    void sftpWithUnsafeOrMissingCredentialsIsNotInstallable()
    {
        const QList<QMap<QString, QString>> unsafe {
            { { "user", "user" }, { "password", "x; reboot" } },
            { { "user", "[user" }, { "password", "Abc123xyz" } },
            { { "user", "$(id)" }, { "password", "Abc123xyz" } },
            { { "user", "user" } },
        };
        for (const QMap<QString, QString> &settings : unsafe) {
            QVERIFY(!isInstallable({ DockerContainer::Sftp, 2222, TransportProto::Tcp, settings }));
        }
        QVERIFY(isInstallable({ DockerContainer::Sftp, 2222, TransportProto::Tcp,
                                { { "user", "user" }, { "password", "Abc123xyz" } } }));
    }

    void tProxyWithUnsafeSettingsIsNotInstallable()
    {
        const QMap<QString, QString> valid { { "http_port", "80" },
                                             { "hostname", "proxy.example.org" },
                                             { "email", "admin@example.org" } };
        QVERIFY(isInstallable({ DockerContainer::TProxy, 443, TransportProto::Tcp, valid }));

        const QList<QPair<QString, QString>> unsafe { { "http_port", "80; id" }, { "http_port", "0" },
                                                      { "http_port", "70000" }, { "hostname", "a b" },
                                                      { "email", "admin @example.org" }, { "unknown", "x" } };
        for (const auto &[key, value] : unsafe) {
            QMap<QString, QString> settings = valid;
            settings.insert(key, value);
            QVERIFY2(!isInstallable({ DockerContainer::TProxy, 443, TransportProto::Tcp, settings }), qPrintable(key));
        }
    }

    void replaceRemovesServicesMissingInArchive()
    {
        const RestorePlan plan = buildRestorePlan({ awg2 }, { awg2, dns, sftp }, {}, true);
        QCOMPARE(plan.toRemove, (QList<DockerContainer> { DockerContainer::Dns, DockerContainer::Sftp }));
    }

    void replaceReinstallsSftpOnCredentialsMismatch()
    {
        ContainerEndpoint installedSftp = sftp;
        installedSftp.installSettings["password"] = "other";
        const RestorePlan plan = buildRestorePlan({ sftp }, { installedSftp }, {}, true);
        QCOMPARE(plan.toRemove, (QList<DockerContainer> { DockerContainer::Sftp }));
        QCOMPARE(plan.toInstall, (QList<ContainerEndpoint> { sftp }));
    }

    void replaceClearsServiceWithoutPublishedPort()
    {
        const ContainerEndpoint dnsOtherPort { DockerContainer::Dns, 5353, TransportProto::Tcp };
        const RestorePlan plan = buildRestorePlan({ dns }, { dnsOtherPort }, {}, true);
        QCOMPARE(plan.toClear, (QList<DockerContainer> { DockerContainer::Dns }));
        QVERIFY(plan.toInstall.isEmpty());
    }

    void unpublishedPortIsNeverChecked()
    {
        const RestorePlan plan = buildRestorePlan({ dns, sftp }, {}, {}, false);
        QCOMPARE(installsNeedingPortCheck(plan, {}), (QList<ContainerEndpoint> { sftp }));
    }

    void manifestRoundTrip()
    {
        const QString text = manifestText({ awg2, xray });
        QCOMPARE(text, QStringLiteral("amnezia-awg2 51820 udp\namnezia-xray 443 tcp\n"));
        const ServerSnapshot snapshot =
                parseSnapshot("[MANIFEST] amnezia-awg2 51820 udp\n[MANIFEST] amnezia-xray 443 tcp\n");
        QCOMPARE(snapshot.archive, (QList<ContainerEndpoint> { awg2, xray }));
    }

    void legacyArchiveUsesDefaults()
    {
        const ServerSnapshot snapshot = parseSnapshot("[MANIFEST] amnezia-wireguard\n");
        const Proto proto = ContainerUtils::defaultProtocol(DockerContainer::WireGuard);
        QCOMPARE(snapshot.archive.size(), 1);
        QCOMPARE(snapshot.archive.first().port, ProtocolUtils::defaultPort(proto));
        QCOMPARE(snapshot.archive.first().transportProto, ProtocolUtils::defaultTransportProto(proto));
    }

    void deprecatedAndUnknownNamesAreSkipped()
    {
        const ServerSnapshot snapshot = parseSnapshot(
                "[MANIFEST] amnezia-awg 51820 udp\n[MANIFEST] amnezia-openvpn-cloak\n[MANIFEST] amnezia-something\n"
                "[MANIFEST] amnezia-xray 443 tcp\n");
        QCOMPARE(snapshot.archive, (QList<ContainerEndpoint> { xray }));
        QCOMPARE(snapshot.skippedArchiveNames,
                 (QStringList { "amnezia-awg", "amnezia-openvpn-cloak", "amnezia-something" }));
    }

    void malformedManifestLines()
    {
        const ServerSnapshot snapshot = parseSnapshot("[MANIFEST] amnezia-awg2 abc sctp\n[INFO] noise\n\n[MANIFEST]\n");
        const Proto proto = ContainerUtils::defaultProtocol(DockerContainer::Awg2);
        QCOMPARE(snapshot.archive.size(), 1);
        QCOMPARE(snapshot.archive.first().port, ProtocolUtils::defaultPort(proto));
        QCOMPARE(snapshot.archive.first().transportProto, ProtocolUtils::defaultTransportProto(proto));
    }

    void stoppedContainersAreParsed()
    {
        QCOMPARE(parseSnapshot("[STOPPED] amnezia-xray\n").stopped, (QList<DockerContainer> { DockerContainer::Xray }));
    }

    void runningContainersAreParsedWithPublishedPort()
    {
        const ServerSnapshot snapshot = parseSnapshot("[RUNNING] amnezia-openvpn-cloak 443 tcp\n[RUNNING] amnezia-dns\n"
                                                      "[RUNNING] nginx 80 tcp\n");
        QCOMPARE(snapshot.running, (QList<ContainerEndpoint> { { DockerContainer::Cloak, 443, TransportProto::Tcp },
                                                                { DockerContainer::Dns, 0, TransportProto::Udp } }));
    }

    void runningContainerMissedByScanIsAddedOnce()
    {
        const ContainerEndpoint cloak { DockerContainer::Cloak, 443, TransportProto::Tcp };
        const ContainerEndpoint awg2FromSnapshot { DockerContainer::Awg2, 51820, TransportProto::Tcp };
        QCOMPARE(withMissingEndpoints({ awg2 }, { awg2FromSnapshot, cloak }), (QList<ContainerEndpoint> { awg2, cloak }));
    }

    void replaceRemovesRunningDeprecatedContainerAndReusesItsPort()
    {
        const ContainerEndpoint cloak { DockerContainer::Cloak, 443, TransportProto::Tcp };
        const ContainerEndpoint openVpnOnCloakPort { DockerContainer::OpenVpn, 443, TransportProto::Tcp };
        const QList<ContainerEndpoint> installed = withMissingEndpoints({ awg2 }, { cloak });

        const RestorePlan plan = buildRestorePlan({ awg2, openVpnOnCloakPort }, installed, {}, true);
        QCOMPARE(plan.toRemove, (QList<DockerContainer> { DockerContainer::Cloak }));
        QCOMPARE(plan.toClear, (QList<DockerContainer> { DockerContainer::Awg2 }));
        QCOMPARE(plan.toInstall, (QList<ContainerEndpoint> { openVpnOnCloakPort }));
        QVERIFY(installsNeedingPortCheck(plan, installed).isEmpty());
    }

    void addKeepsRunningDeprecatedContainer()
    {
        const ContainerEndpoint cloak { DockerContainer::Cloak, 443, TransportProto::Tcp };
        const RestorePlan plan = buildRestorePlan({ awg2 }, withMissingEndpoints({}, { cloak }), {}, false);
        QVERIFY(plan.toRemove.isEmpty());
        QCOMPARE(plan.untouched, (QList<DockerContainer> { DockerContainer::Cloak }));
    }

    void snapshotScriptReportsRunningContainers()
    {
        const QString script = BackupController::snapshotScript("/var/backups/amnezia", "a.tgz");
        QVERIFY(script.contains("[RUNNING] \\1 \\2 \\3"));
        QVERIFY(script.indexOf("PUBLISHED=$(sudo docker ps") < script.indexOf("[RUNNING]"));
    }

    void addInstallsMissingAndKeepsExisting()
    {
        const RestorePlan plan = buildRestorePlan({ awg2, xray }, { awg2, wg }, {}, false);
        QCOMPARE(plan.toInstall, (QList<ContainerEndpoint> { xray }));
        QVERIFY(plan.toClear.isEmpty());
        QVERIFY(plan.toRemove.isEmpty());
        QCOMPARE(plan.untouched, (QList<DockerContainer> { DockerContainer::Awg2, DockerContainer::WireGuard }));
    }

    void replaceClearsExistingAndRemovesExtra()
    {
        const ContainerEndpoint dns { DockerContainer::Dns, 53, TransportProto::Udp };
        const RestorePlan plan = buildRestorePlan({ awg2, xray }, { awg2, wg, dns }, {}, true);
        QCOMPARE(plan.toInstall, (QList<ContainerEndpoint> { xray }));
        QCOMPARE(plan.toClear, (QList<DockerContainer> { DockerContainer::Awg2 }));
        QCOMPARE(plan.toRemove, (QList<DockerContainer> { DockerContainer::WireGuard, DockerContainer::Dns }));
        QVERIFY(plan.untouched.isEmpty());
    }

    void replaceReinstallsOnEndpointMismatch()
    {
        const ContainerEndpoint awg2OtherPort { DockerContainer::Awg2, 40000, TransportProto::Udp };
        const RestorePlan plan = buildRestorePlan({ awg2 }, { awg2OtherPort }, {}, true);
        QCOMPARE(plan.toRemove, (QList<DockerContainer> { DockerContainer::Awg2 }));
        QCOMPARE(plan.toInstall, (QList<ContainerEndpoint> { awg2 }));
        QVERIFY(plan.toClear.isEmpty());
    }

    void emptyServerInstallsEverythingInBothModes()
    {
        for (bool replaceMode : { false, true }) {
            const RestorePlan plan = buildRestorePlan({ awg2, xray }, {}, {}, replaceMode);
            QCOMPARE(plan.toInstall, (QList<ContainerEndpoint> { awg2, xray }));
            QVERIFY(plan.toRemove.isEmpty());
            QVERIFY(!plan.isEmpty());
        }
    }

    void emptyArchiveNeverRemoves()
    {
        const RestorePlan plan = buildRestorePlan({}, { awg2, wg }, {}, true);
        QVERIFY(plan.isEmpty());
        QVERIFY(plan.toRemove.isEmpty());
    }

    void stoppedContainerCountsAsInstalled()
    {
        const RestorePlan addPlan = buildRestorePlan({ xray }, {}, { DockerContainer::Xray }, false);
        QVERIFY(addPlan.toInstall.isEmpty());
        QCOMPARE(addPlan.untouched, (QList<DockerContainer> { DockerContainer::Xray }));
        QVERIFY(addPlan.isEmpty());

        const RestorePlan replacePlan = buildRestorePlan({ xray }, {}, { DockerContainer::Xray }, true);
        QCOMPARE(replacePlan.toRemove, (QList<DockerContainer> { DockerContainer::Xray }));
        QCOMPARE(replacePlan.toInstall, (QList<ContainerEndpoint> { xray }));
    }

    void portFreedByRemovalIsNotChecked()
    {
        const ContainerEndpoint wgOnAwgPort { DockerContainer::WireGuard, 51820, TransportProto::Udp };
        const QList<ContainerEndpoint> installed { wgOnAwgPort };
        const RestorePlan plan = buildRestorePlan({ awg2, xray }, installed, {}, true);
        QCOMPARE(installsNeedingPortCheck(plan, installed), (QList<ContainerEndpoint> { xray }));
    }

    void xrayPortFreedOnOneTransportOnlyIsChecked()
    {
        const ContainerEndpoint openVpnTcp { DockerContainer::OpenVpn, 8443, TransportProto::Tcp };
        const ContainerEndpoint xrayOnSamePort { DockerContainer::Xray, 8443, TransportProto::Tcp };
        const QList<ContainerEndpoint> installed { openVpnTcp };
        const RestorePlan plan = buildRestorePlan({ xrayOnSamePort }, installed, {}, true);
        QCOMPARE(installsNeedingPortCheck(plan, installed), (QList<ContainerEndpoint> { xrayOnSamePort }));
    }

    void removedXrayFreesBothTransports()
    {
        const ContainerEndpoint xrayOnAwgPort { DockerContainer::Xray, 51820, TransportProto::Tcp };
        const QList<ContainerEndpoint> installed { xrayOnAwgPort };
        const RestorePlan plan = buildRestorePlan({ awg2 }, installed, {}, true);
        QVERIFY(installsNeedingPortCheck(plan, installed).isEmpty());
    }

    void xrayPortIsCheckedOnBothTransports()
    {
        QCOMPARE(portCheckEndpoint(xray).transportProto, TransportProto::TcpAndUdp);
        QCOMPARE(portCheckEndpoint(xray).port, xray.port);
        QCOMPARE(portCheckEndpoint(awg2), awg2);

        InstallerBase installer;
        const ContainerConfig config =
                installer.createBaseConfig(DockerContainer::Xray, xray.port, portCheckEndpoint(xray).transportProto);
        QCOMPARE(config.protocolConfig.transportProto(), QStringLiteral("tcpandudp"));
    }

    void sameNumberOtherTransportIsChecked()
    {
        const ContainerEndpoint openVpnTcp { DockerContainer::OpenVpn, 51820, TransportProto::Tcp };
        const QList<ContainerEndpoint> installed { openVpnTcp };
        const RestorePlan plan = buildRestorePlan({ awg2 }, installed, {}, true);
        QCOMPARE(installsNeedingPortCheck(plan, installed), (QList<ContainerEndpoint> { awg2 }));
    }

    void installWithSecondPortNotFreedIsChecked()
    {
        const ContainerEndpoint tProxy { DockerContainer::TProxy, 443, TransportProto::Tcp,
                                         { { "http_port", "80" },
                                           { "hostname", "proxy.example.org" },
                                           { "email", "admin@example.org" } } };
        const QList<ContainerEndpoint> installed { xray };
        const RestorePlan plan = buildRestorePlan({ tProxy }, installed, {}, true);
        QCOMPARE(installsNeedingPortCheck(plan, installed), (QList<ContainerEndpoint> { tProxy }));
    }

    void installWithAllPortsFreedIsNotChecked()
    {
        const ContainerEndpoint tProxy { DockerContainer::TProxy, 443, TransportProto::Tcp,
                                         { { "http_port", "80" },
                                           { "hostname", "proxy.example.org" },
                                           { "email", "admin@example.org" } } };
        ContainerEndpoint installedTProxy = tProxy;
        installedTProxy.installSettings["hostname"] = "old.example.org";
        const QList<ContainerEndpoint> installed { installedTProxy };
        const RestorePlan plan = buildRestorePlan({ tProxy }, installed, {}, true);
        QCOMPARE(plan.toRemove, (QList<DockerContainer> { DockerContainer::TProxy }));
        QVERIFY(installsNeedingPortCheck(plan, installed).isEmpty());
    }

    void cancelInstallKeepsInstalledContainer()
    {
        const ContainerEndpoint awg2OtherPort { DockerContainer::Awg2, 40000, TransportProto::Udp };
        RestorePlan plan = buildRestorePlan({ awg2, xray }, { awg2OtherPort, wg }, {}, true);
        cancelInstall(plan, DockerContainer::Awg2);
        QCOMPARE(plan.toInstall, (QList<ContainerEndpoint> { xray }));
        QCOMPARE(plan.toRemove, (QList<DockerContainer> { DockerContainer::WireGuard }));
        QCOMPARE(plan.untouched, (QList<DockerContainer> { DockerContainer::Awg2 }));
    }

    void cancelLastInstallMakesPlanEmpty()
    {
        RestorePlan plan = buildRestorePlan({ xray }, { wg }, {}, true);
        cancelInstall(plan, DockerContainer::Xray);
        QVERIFY(plan.isEmpty());
    }

    void cancelledReinstallRechecksPortItWouldHaveFreed()
    {
        const ContainerEndpoint awg2OnOldPort { DockerContainer::Awg2, 40000, TransportProto::Udp };
        const ContainerEndpoint openVpnOnThatPort { DockerContainer::OpenVpn, 40000, TransportProto::Udp };
        const QList<ContainerEndpoint> installed { awg2OnOldPort, wg };
        RestorePlan plan = buildRestorePlan({ awg2, openVpnOnThatPort }, installed, {}, true);

        const QList<ContainerEndpoint> cancelled = cancelInstallsWithBusyPorts(
                plan, installed, [](const ContainerEndpoint &endpoint) { return endpoint.port != 443; });

        QCOMPARE(cancelled, (QList<ContainerEndpoint> { awg2, openVpnOnThatPort }));
        QVERIFY(plan.isEmpty());
    }

    void freePortsCancelNothing()
    {
        RestorePlan plan = buildRestorePlan({ awg2, xray }, {}, {}, false);
        const QList<ContainerEndpoint> cancelled =
                cancelInstallsWithBusyPorts(plan, {}, [](const ContainerEndpoint &) { return false; });
        QVERIFY(cancelled.isEmpty());
        QCOMPARE(plan.toInstall, (QList<ContainerEndpoint> { awg2, xray }));
    }

    void backupScriptListsExactlyGivenContainers()
    {
        const QString script = BackupController::backupScript("/var/backups/amnezia", "1_2_3_4", { awg2, xray });
        QVERIFY(script.contains("\"amnezia-awg2\""));
        QVERIFY(script.contains("\"amnezia-xray\""));
        QVERIFY(!script.contains("amnezia-openvpn"));
        QVERIFY(script.contains("amnezia-awg2 51820 udp"));
        QVERIFY(script.contains("manifest.txt"));
        QVERIFY(!script.contains("|| true"));
    }

    void fixedPortContainerIsClearedDespiteReportedPort()
    {
        const ContainerEndpoint ipsecArchived { DockerContainer::Ipsec, 500, TransportProto::Udp };
        const ContainerEndpoint ipsecInstalled { DockerContainer::Ipsec, 4500, TransportProto::Udp };
        const RestorePlan plan = buildRestorePlan({ ipsecArchived }, { ipsecInstalled }, {}, true);
        QCOMPARE(plan.toClear, (QList<DockerContainer> { DockerContainer::Ipsec }));
        QVERIFY(plan.toInstall.isEmpty());
        QVERIFY(plan.toRemove.isEmpty());
    }

    void restoreScriptRestoresOnlyListedContainers()
    {
        const QString script = BackupController::restoreScript("/var/backups/amnezia", "1_2_3_4_-_x.tgz",
                                                               { DockerContainer::Awg2, DockerContainer::Xray });
        QVERIFY(script.contains("\"amnezia-awg2\""));
        QVERIFY(script.contains("\"amnezia-xray\""));
        QVERIFY(!script.contains("amnezia-wireguard"));
        QVERIFY(!script.contains("|| true"));
        QVERIFY(script.contains("-mindepth 1"));
        QVERIFY(script.trimmed().endsWith("echo \"[INFO] Restore completed successfully\""));
    }

    void backupScriptCopiesServiceDataPaths()
    {
        const ContainerEndpoint telemt { DockerContainer::Telemt, 8443, TransportProto::Tcp };
        const ContainerEndpoint socks5 { DockerContainer::Socks5Proxy, 38080, TransportProto::Tcp };
        const QString script =
                BackupController::backupScript("/var/backups/amnezia", "1_2_3_4", { telemt, socks5, dns, sftp });
        QVERIFY(script.contains("\"amnezia-telemt:/opt/amnezia\""));
        QVERIFY(script.contains("\"amnezia-telemt:/data\""));
        QVERIFY(script.contains("\"amnezia-socks5proxy:/usr/local/3proxy/conf\""));
        QVERIFY(!script.contains("\"amnezia-dns:"));
        QVERIFY(!script.contains("\"amnezia-sftp:"));
        QVERIFY(script.contains("amnezia-sftp 2222 tcp password="));
        QVERIFY(script.contains("docker cp -a"));
    }

    void restoreScriptRestoresServiceDataPaths()
    {
        const QString script = BackupController::restoreScript(
                "/var/backups/amnezia", "a.tgz", { DockerContainer::TorWebSite, DockerContainer::Dns });
        QVERIFY(script.contains("\"amnezia-torwebsite:/var/lib/tor/hidden_service\""));
        QVERIFY(!script.contains("\"amnezia-dns:"));
        QVERIFY(script.contains("\"amnezia-dns\""));
        QVERIFY(script.contains("docker cp -a"));
        QVERIFY(script.trimmed().endsWith("echo \"[INFO] Restore completed successfully\""));
    }

    void hostOutputLoggingSkipsManifestSplitAcrossChunks()
    {
        QString pending;
        QVERIFY(BackupController::loggableLines(pending, "[MANIFEST] amnezia-sftp 2222 tcp pass").isEmpty());
        const QStringList lines = BackupController::loggableLines(pending, "word=secret user=user\n[INFO] done\n");
        QCOMPARE(lines, (QStringList { "[INFO] done" }));
        QVERIFY(pending.isEmpty());
    }

    void ipsecIdentityIsPartOfItsData()
    {
        QCOMPARE(dataPaths(DockerContainer::Ipsec),
                 (QStringList { "/opt/amnezia", "/etc/ipsec.d", "/etc/ipsec.conf", "/etc/ipsec.secrets",
                                "/etc/ppp/chap-secrets", "/etc/ppp/options.xl2tpd", "/etc/xl2tpd/xl2tpd.conf" }));

        const ContainerEndpoint ipsec { DockerContainer::Ipsec, 500, TransportProto::Udp };
        const QString backup = BackupController::backupScript("/var/backups/amnezia", "1_2_3_4", { ipsec });
        QVERIFY(backup.contains("\"amnezia-ipsec:/etc/ipsec.d\""));
        QVERIFY(backup.contains("\"amnezia-ipsec:/etc/ipsec.secrets\""));
    }

    void restoreScriptCopiesFilesAndFolders()
    {
        const QString script =
                BackupController::restoreScript("/var/backups/amnezia", "a.tgz", { DockerContainer::Ipsec });
        QVERIFY(script.contains("\"amnezia-ipsec:/etc/ipsec.conf\""));
        QVERIFY(script.contains("if [ -d \"$source\" ]; then"));
        QCOMPARE(script.count("-delete"), 1);
    }

    void archiveDataIsCompleteOnlyWithEveryPath()
    {
        const ServerSnapshot snapshot = parseSnapshot(
                "[DATA] amnezia-awg2 amnezia\n[DATA] amnezia-awg2 container_inspect.json\n"
                "[DATA] amnezia-awg2 amnezia/awg/awg0.conf\n"
                "[DATA] amnezia-ipsec amnezia\n[DATA] amnezia-ipsec ipsec.d\n"
                "[MANIFEST] amnezia-awg2 51820 udp\n[MANIFEST] amnezia-ipsec 500 udp\n[MANIFEST] amnezia-dns 53 udp\n");
        QVERIFY(hasArchiveData(snapshot, DockerContainer::Awg2));
        QVERIFY(!hasArchiveData(snapshot, DockerContainer::Ipsec));
        QVERIFY(hasArchiveData(snapshot, DockerContainer::Dns));
        QVERIFY(!hasArchiveData(snapshot, DockerContainer::Xray));
    }

    void snapshotScriptListsArchiveData()
    {
        QVERIFY(BackupController::snapshotScript("/var/backups/amnezia", "a.tgz").contains("[DATA] "));
    }

    void archiveDataIsIncompleteWithoutServerConfig()
    {
        const ServerSnapshot withoutConfigs =
                parseSnapshot("[DATA] amnezia-awg2 amnezia\n[DATA] amnezia-xray amnezia\n");
        QVERIFY(!hasArchiveData(withoutConfigs, DockerContainer::Awg2));
        QVERIFY(!hasArchiveData(withoutConfigs, DockerContainer::Xray));

        const ServerSnapshot withConfigs = parseSnapshot(
                "[DATA] amnezia-awg2 amnezia\n[DATA] amnezia-awg2 amnezia/awg/awg0.conf\n"
                "[DATA] amnezia-xray amnezia\n[DATA] amnezia-xray amnezia/xray/server.json\n");
        QVERIFY(hasArchiveData(withConfigs, DockerContainer::Awg2));
        QVERIFY(hasArchiveData(withConfigs, DockerContainer::Xray));
    }

    void snapshotScriptLooksForServerConfigs()
    {
        const QString script = BackupController::snapshotScript("/var/backups/amnezia", "a.tgz");
        QVERIFY(script.contains("\"amnezia-xray/amnezia/xray/server.json\""));
        QVERIFY(script.contains("\"amnezia-awg2/amnezia/awg/awg0.conf\""));
        QVERIFY(script.contains("[SNAPSHOT_DONE]"));
    }

    void restoreScriptValidatesEverythingBeforeFirstChange()
    {
        const QString script = BackupController::restoreScript("/var/backups/amnezia", "a.tgz",
                                                               { DockerContainer::Awg2, DockerContainer::Socks5Proxy });
        QCOMPARE(script.count("-delete"), 1);
        const int firstDelete = script.indexOf("-delete");
        QVERIFY(script.indexOf("command -v find") >= 0);
        QVERIFY(script.indexOf("command -v find") < firstDelete);
        QVERIFY(script.indexOf("No data for") >= 0);
        QVERIFY(script.indexOf("No data for") < firstDelete);
    }

    void restoreScriptEscapesFilename()
    {
        const QString script =
                BackupController::restoreScript("/var/backups/amnezia", "it's.tgz", { DockerContainer::Awg2 });
        QVERIFY(script.contains("'it'\\''s.tgz'"));
    }

    void snapshotScriptReportsManifestAndStopped()
    {
        const QString script = BackupController::snapshotScript("/var/backups/amnezia", "a.tgz");
        QVERIFY(script.contains("[MANIFEST]"));
        QVERIFY(script.contains("[STOPPED]"));
        QVERIFY(script.contains("manifest.txt"));
    }

    void snapshotScriptEndsWithCompletionMarker()
    {
        const QString script = BackupController::snapshotScript("/var/backups/amnezia", "a.tgz");
        QVERIFY(script.trimmed().endsWith("echo \"[SNAPSHOT_DONE]\""));
    }

    void endpointFromConfigUsesDefaultTransportWhenConfigHasNone()
    {
        InstallerBase installer;
        const ContainerConfig socks5Config =
                installer.createBaseConfig(DockerContainer::Socks5Proxy, 34097, TransportProto::Tcp);
        QVERIFY(socks5Config.protocolConfig.transportProto().isEmpty());

        const ContainerEndpoint endpoint = endpointFromConfig(DockerContainer::Socks5Proxy, socks5Config);
        QCOMPARE(endpoint.port, 34097);
        QCOMPARE(endpoint.transportProto, TransportProto::Tcp);
    }

    void endpointFromConfigKeepsConfiguredTransport()
    {
        InstallerBase installer;
        const ContainerConfig openVpnConfig =
                installer.createBaseConfig(DockerContainer::OpenVpn, 1194, TransportProto::Tcp);
        QCOMPARE(endpointFromConfig(DockerContainer::OpenVpn, openVpnConfig).transportProto, TransportProto::Tcp);
    }

    void manifestTransportIsIgnoredForFixedTransportProtocols()
    {
        const ServerSnapshot snapshot = parseSnapshot("[MANIFEST] amnezia-socks5proxy 34097 udp\n"
                                                      "[MANIFEST] amnezia-openvpn 1194 tcp\n");
        QCOMPARE(snapshot.archive.at(0).transportProto, TransportProto::Tcp);
        QCOMPARE(snapshot.archive.at(1).transportProto, TransportProto::Tcp);
    }

    void stoppedContainerIsBackedUpFromSavedConfig()
    {
        InstallerBase installer;
        ContainerConfig telemtConfig = installer.createBaseConfig(DockerContainer::Telemt, 8443, TransportProto::Tcp);
        ContainerConfig sftpConfig = installer.createBaseConfig(DockerContainer::Sftp, 2222, TransportProto::Tcp);
        sftpConfig.getSftpProtocolConfig()->userName = "user";
        sftpConfig.getSftpProtocolConfig()->password = "secret";

        const QList<ContainerEndpoint> endpoints =
                stoppedEndpoints({ DockerContainer::Telemt, DockerContainer::Sftp },
                                 { { DockerContainer::Telemt, telemtConfig }, { DockerContainer::Sftp, sftpConfig } });
        QCOMPARE(endpoints.size(), 2);
        QCOMPARE(endpoints.at(0), (ContainerEndpoint { DockerContainer::Telemt, 8443, TransportProto::Tcp }));
        QCOMPARE(endpoints.at(1).installSettings.value("password"), QStringLiteral("secret"));
    }

    void stoppedContainerWithoutPortIsBackedUpWithDefaults()
    {
        InstallerBase installer;
        const ContainerConfig config = installer.createBaseConfig(DockerContainer::Dns, 53, TransportProto::Udp);
        QVERIFY(config.protocolConfig.port().isEmpty());

        const Proto proto = ContainerUtils::defaultProtocol(DockerContainer::Dns);
        QCOMPARE(stoppedEndpoints({ DockerContainer::Dns }, { { DockerContainer::Dns, config } }),
                 (QList<ContainerEndpoint> { { DockerContainer::Dns, ProtocolUtils::defaultPort(proto),
                                               ProtocolUtils::defaultTransportProto(proto) } }));
    }

    void stoppedContainerWithEmptyPublishedPortIsNotBackedUp()
    {
        InstallerBase installer;
        ContainerConfig config = installer.createBaseConfig(DockerContainer::Socks5Proxy, 38080, TransportProto::Tcp);
        config.getSocks5ProxyProtocolConfig()->port.clear();
        QVERIFY(stoppedEndpoints({ DockerContainer::Socks5Proxy }, { { DockerContainer::Socks5Proxy, config } })
                        .isEmpty());
    }

    void stoppedContainerUnknownToAppIsNotBackedUp()
    {
        QVERIFY(stoppedEndpoints({ DockerContainer::Telemt }, {}).isEmpty());
    }

    void stoppedDeprecatedContainerIsNotBackedUp()
    {
        InstallerBase installer;
        const ContainerConfig config = installer.createBaseConfig(DockerContainer::Awg, 51820, TransportProto::Udp);
        QVERIFY(stoppedEndpoints({ DockerContainer::Awg }, { { DockerContainer::Awg, config } }).isEmpty());
    }

    void stoppedContainersScriptReportsCompletion()
    {
        const QString script = BackupController::stoppedContainersScript();
        QVERIFY(script.contains("[STOPPED]"));
        QVERIFY(script.trimmed().endsWith("echo \"[SNAPSHOT_DONE]\""));
        QVERIFY(BackupController::snapshotScript("/var/backups/amnezia", "a.tgz").contains(script.trimmed()));
    }

    void stoppedContainersScriptFailsWhenDockerFails()
    {
        const QString script = BackupController::stoppedContainersScript();
        QCOMPARE(script.count("|| exit 1"), 2);
        QVERIFY(script.indexOf("|| exit 1") < script.indexOf("while read"));
    }

    void archivesKeepNumericOwners()
    {
        QVERIFY(BackupController::backupScript("/var/backups/amnezia", "1_2_3_4", { awg2 })
                        .contains("tar --numeric-owner -czf"));
        QVERIFY(BackupController::restoreScript("/var/backups/amnezia", "a.tgz", { DockerContainer::Awg2 })
                        .contains("tar --numeric-owner -xzf"));
    }

    void snapshotScriptListsOnlyLegacyFoldersWithData()
    {
        const QString script = BackupController::snapshotScript("/var/backups/amnezia", "a.tgz");
        QVERIFY(script.contains("(amnezia-[^/]+)/amnezia/"));
    }

    void destroysBackupableDataWhenRemoving()
    {
        RestorePlan plan;
        plan.toRemove = { DockerContainer::Awg2 };
        QVERIFY(destroysBackupableData(plan));
    }

    void destroysBackupableDataWhenClearing()
    {
        RestorePlan plan;
        plan.toClear = { DockerContainer::Xray };
        QVERIFY(destroysBackupableData(plan));
    }

    void keepsDataWhenOnlyInstalling()
    {
        RestorePlan plan;
        plan.toInstall = { awg2 };
        plan.untouched = { DockerContainer::Xray };
        QVERIFY(!destroysBackupableData(plan));
    }

    void ignoresNonBackupableContainers()
    {
        RestorePlan plan;
        plan.toRemove = { DockerContainer::Awg };
        QVERIFY(!destroysBackupableData(plan));
    }

    void detectsBackupFromAnotherAddress()
    {
        QVERIFY(BackupController::isBackupFromAnotherAddress("/tmp/1_2_3_4 - 07-12-2026_10-00-00.tgz", "5.6.7.8"));
        QVERIFY(!BackupController::isBackupFromAnotherAddress("/tmp/1_2_3_4 - 07-12-2026_10-00-00.tgz", "1.2.3.4"));
        QVERIFY(!BackupController::isBackupFromAnotherAddress("/tmp/backup.tgz", "5.6.7.8"));
        QVERIFY(!BackupController::isBackupFromAnotherAddress("/tmp/my-archive.tgz", "5.6.7.8"));
        QVERIFY(!BackupController::isBackupFromAnotherAddress("/tmp/2001_db8__1 - 07-12-2026_10-00-00.tgz",
                                                              "2001:db8::1"));
        QVERIFY(BackupController::isBackupFromAnotherAddress("/tmp/2001_db8__1 - 07-12-2026_10-00-00.tgz", "2001:db8::2"));
    }

    void backupFilenameAcceptsAnyServerAddress()
    {
        QCOMPARE(BackupController::ipForFilename("1.2.3.4"), QStringLiteral("1_2_3_4"));
        QCOMPARE(BackupController::ipForFilename("2001:db8::1"), QStringLiteral("2001_db8__1"));

        QCOMPARE(BackupController::backupFilenameFromOutput(
                         "[INFO] Backup created: 2001_db8__1 - 07-12-2026_10-00-00.tgz\n"),
                 QStringLiteral("2001_db8__1 - 07-12-2026_10-00-00.tgz"));
        QCOMPARE(BackupController::backupFilenameFromOutput(
                         "[INFO] Backup created: vps_example_com - 07-12-2026_10-00-00.tgz\n"),
                 QStringLiteral("vps_example_com - 07-12-2026_10-00-00.tgz"));
        QVERIFY(BackupController::backupFilenameFromOutput("[INFO] Starting backup...").isEmpty());
    }

    void backupFileInfoShowsOnlyIpv4Address()
    {
        QCOMPARE(BackupController::backupFileInfo("/tmp/1_2_3_4 - 07-12-2026_10-00-00.tgz").serverIp,
                 QStringLiteral("1.2.3.4"));
        QVERIFY(BackupController::backupFileInfo("/tmp/2001_db8__1 - 07-12-2026_10-00-00.tgz").serverIp.isEmpty());
        QVERIFY(BackupController::backupFileInfo("/tmp/vps_example_com - 07-12-2026_10-00-00.tgz").serverIp.isEmpty());
    }

    void uploadedBackupNameCannotRunCommands()
    {
        const QString script =
                BackupController::uploadedBackupMoveScript("/var/backups/amnezia", "/tmp/a.tgz", "x$(id)`id`'\".tgz");
        QCOMPARE(script,
                 QStringLiteral("mkdir -p '/var/backups/amnezia' && mv '/tmp/a.tgz' "
                                "'/var/backups/amnezia/x$(id)`id`'\\''\".tgz'"));
    }

    void backupScriptQuotesServerAddress()
    {
        QVERIFY(BackupController::backupScript("/var/backups/amnezia", "1_2_3_4", { awg2 }).contains("IP_ADDRESS='1_2_3_4'"));
    }
};

QTEST_MAIN(TestBackupRestorePlan)
#include "testBackupRestorePlan.moc"
