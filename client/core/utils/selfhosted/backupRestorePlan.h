#ifndef BACKUPRESTOREPLAN_H
#define BACKUPRESTOREPLAN_H

#include <functional>

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include "core/models/containerConfig.h"
#include "core/utils/containerEnum.h"
#include "core/utils/protocolEnum.h"

namespace amnezia
{
    namespace backupRestore
    {
        struct ContainerEndpoint
        {
            DockerContainer container = DockerContainer::None;
            int port = 0;
            TransportProto transportProto = TransportProto::Udp;
            QMap<QString, QString> installSettings;

            bool operator==(const ContainerEndpoint &other) const;
        };

        struct ServerSnapshot
        {
            QList<ContainerEndpoint> archive;
            QMap<DockerContainer, QStringList> archiveEntries;
            QStringList skippedArchiveNames;
            QList<DockerContainer> stopped;
            QList<ContainerEndpoint> running;
        };

        struct RestorePlan
        {
            QList<DockerContainer> toRemove;
            QList<ContainerEndpoint> toInstall;
            QList<DockerContainer> toClear;
            QList<DockerContainer> untouched;

            bool isEmpty() const;
        };

        bool isBackupable(DockerContainer container);
        QStringList dataPaths(DockerContainer container);
        QString configArchiveEntry(DockerContainer container);
        bool hasPublishedPort(DockerContainer container);
        bool hasArchiveData(const ServerSnapshot &snapshot, DockerContainer container);
        QMap<QString, QString> installSettings(DockerContainer container, const ContainerConfig &config);
        ContainerEndpoint endpointFromConfig(DockerContainer container, const ContainerConfig &config);
        QList<ContainerEndpoint> stoppedEndpoints(const QList<DockerContainer> &stopped,
                                                  const QMap<DockerContainer, ContainerConfig> &savedConfigs);
        void applyInstallSettings(const ContainerEndpoint &endpoint, ContainerConfig &config);
        bool isInstallable(const ContainerEndpoint &endpoint);
        QString manifestText(const QList<ContainerEndpoint> &containers);
        ServerSnapshot parseSnapshot(const QString &scriptOutput);
        QList<ContainerEndpoint> withMissingEndpoints(QList<ContainerEndpoint> installed,
                                                      const QList<ContainerEndpoint> &running);
        RestorePlan buildRestorePlan(const QList<ContainerEndpoint> &archive, const QList<ContainerEndpoint> &installed,
                                     const QList<DockerContainer> &stopped, bool replaceMode);
        ContainerEndpoint portCheckEndpoint(const ContainerEndpoint &endpoint);
        QList<ContainerEndpoint> installsNeedingPortCheck(const RestorePlan &plan,
                                                          const QList<ContainerEndpoint> &installed);
        bool destroysBackupableData(const RestorePlan &plan);
        void cancelInstall(RestorePlan &plan, DockerContainer container);
        QList<ContainerEndpoint> cancelInstallsWithBusyPorts(RestorePlan &plan, const QList<ContainerEndpoint> &installed,
                                                             const std::function<bool(const ContainerEndpoint &)> &isPortBusy);
    }
}

#endif // BACKUPRESTOREPLAN_H
