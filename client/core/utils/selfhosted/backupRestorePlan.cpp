#include "backupRestorePlan.h"

#include <algorithm>

#include <QRegularExpression>
#include <QUrl>

#include "core/protocols/protocolUtils.h"
#include "core/utils/constants/protocolConstants.h"
#include "core/utils/containers/containerUtils.h"

namespace
{
    using namespace amnezia;
    using namespace amnezia::backupRestore;

    const QLatin1String manifestPrefix("[MANIFEST]");
    const QLatin1String stoppedPrefix("[STOPPED]");
    const QLatin1String runningPrefix("[RUNNING]");
    const QLatin1String dataPrefix("[DATA]");

    const ContainerEndpoint *findEndpoint(const QList<ContainerEndpoint> &endpoints, DockerContainer container)
    {
        const auto it = std::find_if(endpoints.cbegin(), endpoints.cend(),
                                     [container](const ContainerEndpoint &endpoint) { return endpoint.container == container; });
        return it == endpoints.cend() ? nullptr : &(*it);
    }

    void putIfNotEmpty(QMap<QString, QString> &settings, const QString &key, const QString &value)
    {
        if (!value.isEmpty()) {
            settings.insert(key, value);
        }
    }

    void assignIfPresent(const QMap<QString, QString> &settings, const QString &key, QString &field)
    {
        const auto it = settings.constFind(key);
        if (it != settings.cend()) {
            field = it.value();
        }
    }

    using PublishedPort = QPair<int, TransportProto>;

    bool publishesBothTransports(DockerContainer container)
    {
        return container == DockerContainer::Xray || container == DockerContainer::SSXray;
    }

    QList<PublishedPort> publishedPorts(const ContainerEndpoint &endpoint)
    {
        QList<PublishedPort> ports;
        if (publishesBothTransports(endpoint.container)) {
            ports = { { endpoint.port, TransportProto::Tcp }, { endpoint.port, TransportProto::Udp } };
        } else {
            ports = { { endpoint.port, endpoint.transportProto } };
        }
        const auto httpPort = endpoint.installSettings.constFind("http_port");
        if (httpPort != endpoint.installSettings.cend()) {
            ports.append({ httpPort->toInt(), TransportProto::Tcp });
        }
        return ports;
    }

    bool isSafeInstallSetting(const QString &key, const QString &value)
    {
        static const QMap<QString, QString> patterns {
            { "http_port", "[0-9]{1,5}" },
            { "hostname", "[A-Za-z0-9]([A-Za-z0-9.-]*[A-Za-z0-9])?" },
            { "email", "[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+" },
            { "user", "[A-Za-z0-9_][A-Za-z0-9_.-]*" },
            { "password", "[A-Za-z0-9._+=,@%-]+" },
        };

        const auto pattern = patterns.constFind(key);
        if (pattern == patterns.cend()
            || !QRegularExpression(QRegularExpression::anchoredPattern(*pattern)).match(value).hasMatch()) {
            return false;
        }
        if (key == "http_port") {
            const int port = value.toInt();
            return port >= 1 && port <= 65535;
        }
        return true;
    }

    ContainerEndpoint endpointFromManifestFields(DockerContainer container, const QStringList &fields)
    {
        const Proto protocol = ContainerUtils::defaultProtocol(container);

        ContainerEndpoint endpoint;
        endpoint.container = container;

        const int port = fields.value(1).toInt();
        endpoint.port = port > 0 ? port : ProtocolUtils::defaultPort(protocol);

        const QString transport = fields.value(2).toLower();
        const bool isTransportSelectable = ProtocolUtils::defaultTransportProtoChangeable(protocol);
        if (isTransportSelectable && transport == ProtocolUtils::transportProtoToString(TransportProto::Udp)) {
            endpoint.transportProto = TransportProto::Udp;
        } else if (isTransportSelectable && transport == ProtocolUtils::transportProtoToString(TransportProto::Tcp)) {
            endpoint.transportProto = TransportProto::Tcp;
        } else {
            endpoint.transportProto = ProtocolUtils::defaultTransportProto(protocol);
        }

        for (const QString &field : fields.mid(3)) {
            const int separator = field.indexOf('=');
            if (separator > 0) {
                endpoint.installSettings.insert(field.left(separator),
                                                QUrl::fromPercentEncoding(field.mid(separator + 1).toUtf8()));
            }
        }
        return endpoint;
    }
}

namespace amnezia::backupRestore
{
    bool ContainerEndpoint::operator==(const ContainerEndpoint &other) const
    {
        return container == other.container && port == other.port && transportProto == other.transportProto
                && installSettings == other.installSettings;
    }

    bool RestorePlan::isEmpty() const
    {
        return toInstall.isEmpty() && toClear.isEmpty();
    }

    bool isBackupable(DockerContainer container)
    {
        if (container == DockerContainer::None || container == DockerContainer::Awg
            || ContainerUtils::isUnsupportedContainer(container)) {
            return false;
        }
        return true;
    }

    QStringList dataPaths(DockerContainer container)
    {
        switch (container) {
        case DockerContainer::Socks5Proxy: return { "/usr/local/3proxy/conf" };
        case DockerContainer::MtProxy:
        case DockerContainer::Telemt:
        case DockerContainer::TProxy: return { "/opt/amnezia", "/data" };
        case DockerContainer::TorWebSite: return { "/var/lib/tor/hidden_service" };
        case DockerContainer::Ipsec:
            return { "/opt/amnezia",          "/etc/ipsec.d",            "/etc/ipsec.conf", "/etc/ipsec.secrets",
                     "/etc/ppp/chap-secrets", "/etc/ppp/options.xl2tpd", "/etc/xl2tpd/xl2tpd.conf" };
        case DockerContainer::Sftp:
        case DockerContainer::Dns:
        case DockerContainer::None: return {};
        default: return { "/opt/amnezia" };
        }
    }

    QString configArchiveEntry(DockerContainer container)
    {
        QString configPath;
        if (container == DockerContainer::Xray) {
            configPath = protocols::xray::serverConfigPath;
        } else if (container == DockerContainer::Awg2) {
            configPath = protocols::awg::serverConfigPath;
        }

        const QStringList paths = dataPaths(container);
        for (const QString &path : paths) {
            if (configPath.startsWith(path + '/')) {
                return path.section('/', -1) + configPath.mid(path.size());
            }
        }
        return {};
    }

    bool hasArchiveData(const ServerSnapshot &snapshot, DockerContainer container)
    {
        const QStringList entries = snapshot.archiveEntries.value(container);
        const QString configEntry = configArchiveEntry(container);
        if (!configEntry.isEmpty() && !entries.contains(configEntry)) {
            return false;
        }

        const QStringList paths = dataPaths(container);
        return std::all_of(paths.cbegin(), paths.cend(),
                           [&entries](const QString &path) { return entries.contains(path.section('/', -1)); });
    }

    bool hasPublishedPort(DockerContainer container)
    {
        return container != DockerContainer::Dns && container != DockerContainer::TorWebSite;
    }

    QMap<QString, QString> installSettings(DockerContainer container, const ContainerConfig &config)
    {
        QMap<QString, QString> settings;
        if (container == DockerContainer::Sftp) {
            if (const SftpProtocolConfig *sftp = config.getSftpProtocolConfig()) {
                putIfNotEmpty(settings, "user", sftp->userName);
                putIfNotEmpty(settings, "password", sftp->password);
            }
        } else if (container == DockerContainer::TProxy) {
            if (const TProxyProtocolConfig *tProxy = config.getTProxyProtocolConfig()) {
                putIfNotEmpty(settings, "http_port", tProxy->httpPort);
                putIfNotEmpty(settings, "hostname", tProxy->hostname);
                putIfNotEmpty(settings, "email", tProxy->acmeEmail);
            }
        }
        return settings;
    }

    ContainerEndpoint endpointFromConfig(DockerContainer container, const ContainerConfig &config)
    {
        const Proto protocol = ContainerUtils::defaultProtocol(container);
        const int port = config.protocolConfig.port().toInt();
        const QString transport = config.protocolConfig.transportProto();
        return { container, port > 0 ? port : ProtocolUtils::defaultPort(protocol),
                 transport.isEmpty() ? ProtocolUtils::defaultTransportProto(protocol)
                                     : ProtocolUtils::transportProtoFromString(transport),
                 installSettings(container, config) };
    }

    QList<ContainerEndpoint> stoppedEndpoints(const QList<DockerContainer> &stopped,
                                              const QMap<DockerContainer, ContainerConfig> &savedConfigs)
    {
        QList<ContainerEndpoint> endpoints;
        for (DockerContainer container : stopped) {
            const auto saved = savedConfigs.constFind(container);
            if (!isBackupable(container) || saved == savedConfigs.cend()) {
                continue;
            }
            const bool needsSavedPort =
                    hasPublishedPort(container) && ContainerUtils::fixedPortsForContainer(container).isEmpty();
            if (needsSavedPort && saved->protocolConfig.port().toInt() <= 0) {
                continue;
            }
            endpoints.append(endpointFromConfig(container, *saved));
        }
        return endpoints;
    }

    void applyInstallSettings(const ContainerEndpoint &endpoint, ContainerConfig &config)
    {
        if (endpoint.container == DockerContainer::Sftp) {
            if (SftpProtocolConfig *sftp = config.getSftpProtocolConfig()) {
                assignIfPresent(endpoint.installSettings, "user", sftp->userName);
                assignIfPresent(endpoint.installSettings, "password", sftp->password);
            }
        } else if (endpoint.container == DockerContainer::TProxy) {
            if (TProxyProtocolConfig *tProxy = config.getTProxyProtocolConfig()) {
                assignIfPresent(endpoint.installSettings, "http_port", tProxy->httpPort);
                assignIfPresent(endpoint.installSettings, "hostname", tProxy->hostname);
                assignIfPresent(endpoint.installSettings, "email", tProxy->acmeEmail);
            }
        }
    }

    bool isInstallable(const ContainerEndpoint &endpoint)
    {
        const QMap<QString, QString> &settings = endpoint.installSettings;
        for (auto it = settings.cbegin(); it != settings.cend(); ++it) {
            if (!isSafeInstallSetting(it.key(), it.value())) {
                return false;
            }
        }
        if (endpoint.container == DockerContainer::TProxy) {
            return settings.contains("hostname") && settings.contains("email");
        }
        if (endpoint.container == DockerContainer::Sftp) {
            return settings.contains("user") && settings.contains("password");
        }
        return true;
    }

    QString manifestText(const QList<ContainerEndpoint> &containers)
    {
        QString text;
        for (const ContainerEndpoint &endpoint : containers) {
            QString line = QStringLiteral("%1 %2 %3")
                                   .arg(ContainerUtils::containerToString(endpoint.container))
                                   .arg(endpoint.port)
                                   .arg(ProtocolUtils::transportProtoToString(endpoint.transportProto));
            for (auto it = endpoint.installSettings.cbegin(); it != endpoint.installSettings.cend(); ++it) {
                line += QStringLiteral(" %1=%2").arg(it.key(), QString::fromLatin1(QUrl::toPercentEncoding(it.value())));
            }
            text += line + '\n';
        }
        return text;
    }

    ServerSnapshot parseSnapshot(const QString &scriptOutput)
    {
        ServerSnapshot snapshot;

        const QStringList lines = scriptOutput.split('\n', Qt::SkipEmptyParts);
        for (const QString &rawLine : lines) {
            const QString line = rawLine.trimmed();

            if (line.startsWith(manifestPrefix)) {
                const QStringList fields = line.mid(manifestPrefix.size()).split(' ', Qt::SkipEmptyParts);
                if (fields.isEmpty()) {
                    continue;
                }

                const DockerContainer container = ContainerUtils::containerFromString(fields.first());
                if (!isBackupable(container)) {
                    snapshot.skippedArchiveNames.append(fields.first());
                } else if (!findEndpoint(snapshot.archive, container)) {
                    snapshot.archive.append(endpointFromManifestFields(container, fields));
                }
            } else if (line.startsWith(dataPrefix)) {
                const QStringList fields = line.mid(dataPrefix.size()).split(' ', Qt::SkipEmptyParts);
                const DockerContainer container = ContainerUtils::containerFromString(fields.value(0));
                if (container != DockerContainer::None && fields.size() == 2) {
                    snapshot.archiveEntries[container].append(fields.at(1));
                }
            } else if (line.startsWith(stoppedPrefix)) {
                const DockerContainer container =
                        ContainerUtils::containerFromString(line.mid(stoppedPrefix.size()).trimmed());
                if (container != DockerContainer::None && !snapshot.stopped.contains(container)) {
                    snapshot.stopped.append(container);
                }
            } else if (line.startsWith(runningPrefix)) {
                const QStringList fields = line.mid(runningPrefix.size()).split(' ', Qt::SkipEmptyParts);
                const DockerContainer container = ContainerUtils::containerFromString(fields.value(0));
                if (container != DockerContainer::None && !findEndpoint(snapshot.running, container)) {
                    snapshot.running.append({ container, fields.value(1).toInt(),
                                              ProtocolUtils::transportProtoFromString(fields.value(2)), {} });
                }
            }
        }
        return snapshot;
    }

    QList<ContainerEndpoint> withMissingEndpoints(QList<ContainerEndpoint> installed,
                                                  const QList<ContainerEndpoint> &running)
    {
        for (const ContainerEndpoint &endpoint : running) {
            if (!findEndpoint(installed, endpoint.container)) {
                installed.append(endpoint);
            }
        }
        return installed;
    }

    RestorePlan buildRestorePlan(const QList<ContainerEndpoint> &archive, const QList<ContainerEndpoint> &installed,
                                 const QList<DockerContainer> &stopped, bool replaceMode)
    {
        RestorePlan plan;
        if (archive.isEmpty()) {
            return plan;
        }

        for (const ContainerEndpoint &archived : archive) {
            const ContainerEndpoint *existing = findEndpoint(installed, archived.container);
            const bool isStopped = stopped.contains(archived.container);

            if (!existing && !isStopped) {
                plan.toInstall.append(archived);
            } else if (replaceMode) {
                const bool matchesByContainer = !ContainerUtils::fixedPortsForContainer(archived.container).isEmpty()
                        || !hasPublishedPort(archived.container);
                if (existing && (matchesByContainer || *existing == archived)) {
                    plan.toClear.append(archived.container);
                } else {
                    plan.toInstall.append(archived);
                }
            }
        }

        QList<DockerContainer> present;
        for (const ContainerEndpoint &existing : installed) {
            present.append(existing.container);
        }
        present.append(stopped);

        for (DockerContainer container : present) {
            if (!replaceMode) {
                plan.untouched.append(container);
            } else if (!plan.toClear.contains(container)) {
                plan.toRemove.append(container);
            }
        }
        return plan;
    }

    ContainerEndpoint portCheckEndpoint(const ContainerEndpoint &endpoint)
    {
        ContainerEndpoint checked = endpoint;
        if (publishesBothTransports(endpoint.container)) {
            checked.transportProto = TransportProto::TcpAndUdp;
        }
        return checked;
    }

    QList<ContainerEndpoint> installsNeedingPortCheck(const RestorePlan &plan,
                                                      const QList<ContainerEndpoint> &installed)
    {
        QList<PublishedPort> freedPorts;
        for (const ContainerEndpoint &existing : installed) {
            if (plan.toRemove.contains(existing.container)) {
                freedPorts.append(publishedPorts(existing));
            }
        }

        QList<ContainerEndpoint> endpoints;
        for (const ContainerEndpoint &toInstall : plan.toInstall) {
            if (!hasPublishedPort(toInstall.container)) {
                continue;
            }
            const QList<PublishedPort> ports = publishedPorts(toInstall);
            const bool isFreedByRemoval = std::all_of(ports.cbegin(), ports.cend(), [&](const PublishedPort &port) {
                return freedPorts.contains(port);
            });
            if (!isFreedByRemoval) {
                endpoints.append(toInstall);
            }
        }
        return endpoints;
    }

    bool destroysBackupableData(const RestorePlan &plan)
    {
        const QList<DockerContainer> destroyed = plan.toRemove + plan.toClear;
        return std::any_of(destroyed.cbegin(), destroyed.cend(), isBackupable);
    }

    void cancelInstall(RestorePlan &plan, DockerContainer container)
    {
        plan.toInstall.removeIf([container](const ContainerEndpoint &endpoint) { return endpoint.container == container; });
        if (plan.toRemove.removeAll(container) > 0) {
            plan.untouched.append(container);
        }
    }

    QList<ContainerEndpoint> cancelInstallsWithBusyPorts(RestorePlan &plan, const QList<ContainerEndpoint> &installed,
                                                         const std::function<bool(const ContainerEndpoint &)> &isPortBusy)
    {
        QList<ContainerEndpoint> cancelled;
        QList<DockerContainer> checked;

        bool planChanged = true;
        while (planChanged) {
            planChanged = false;
            const QList<ContainerEndpoint> pending = installsNeedingPortCheck(plan, installed);
            for (const ContainerEndpoint &endpoint : pending) {
                if (checked.contains(endpoint.container)) {
                    continue;
                }
                checked.append(endpoint.container);

                if (isPortBusy(endpoint)) {
                    cancelInstall(plan, endpoint.container);
                    cancelled.append(endpoint);
                    planChanged = true;
                    break;
                }
            }
        }
        return cancelled;
    }
}
