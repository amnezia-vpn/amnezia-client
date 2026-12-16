#ifndef BACKUPCONTROLLER_H
#define BACKUPCONTROLLER_H

#include <QObject>
#include <QStringList>

#include "core/utils/commonStructs.h"
#include "core/utils/containerEnum.h"
#include "core/utils/errorCodes.h"
#include "core/utils/selfhosted/backupRestorePlan.h"
#include "core/utils/selfhosted/sshSession.h"

class InstallController;
class ServersController;

using namespace amnezia;

class BackupController : public QObject
{
    Q_OBJECT
public:
    struct BackupFileInfo
    {
        QString fileName;
        QString serverIp;
    };

    struct RestoreResult
    {
        QStringList restored;
        QStringList removed;
        QStringList skipped;
        bool serverAddressChanged = false;
    };

    explicit BackupController(ServersController *serversController, InstallController *installController,
                              QObject *parent = nullptr);

    void createAndDownloadBackup(const QString &serverId, bool downloadToDevice, bool deleteFromServer);
    void restoreFromBackup(const QString &serverId, const QString &localPath, bool replaceMode);

    ErrorCode createBackup(const QString &serverId, QString &backupFilename);
    ErrorCode downloadBackup(const ServerCredentials &credentials, const QString &backupFilename, const QString &localPath);
    ErrorCode uploadBackup(const ServerCredentials &credentials, const QString &localPath, QString &remoteFilename);
    ErrorCode deleteBackup(const ServerCredentials &credentials, const QString &backupFilename);

    static BackupFileInfo backupFileInfo(const QString &backupFilePath);
    static QString defaultDownloadPath(const QString &backupFilename);
    static bool isBackupFromAnotherAddress(const QString &backupFilePath, const QString &hostName);
    static QString ipForFilename(const QString &hostName);
    static QString backupFilenameFromOutput(const QString &scriptOutput);
    static QString uploadedBackupMoveScript(const QString &backupDir, const QString &tmpRemotePath,
                                            const QString &filename);

    static QString backupScript(const QString &backupDir, const QString &ipAddress,
                                const QList<backupRestore::ContainerEndpoint> &containers);
    static QString stoppedContainersScript();
    static QString snapshotScript(const QString &backupDir, const QString &backupFilename);
    static QString restoreScript(const QString &backupDir, const QString &backupFilename,
                                 const QList<DockerContainer> &containers);
    static QStringList loggableLines(QString &pending, const QString &chunk);

signals:
    void backupCreated(const QString &backupFilename);
    void backupDownloaded(const QString &localPath);
    void safetyBackupKept(const QString &localPath);
    void restoreFinished(const BackupController::RestoreResult &result);
    void progressChanged(int percent, const QString &message);
    void errorOccurred(const QString &errorMessage);

private:
    ErrorCode runBackupScript(const ServerCredentials &credentials, const QString &script, QString &backupFilename);
    ErrorCode runHostScript(const ServerCredentials &credentials, const QString &script);
    ErrorCode readLocalFile(const QString &localPath, QByteArray &data);
    ErrorCode installedEndpoints(const ServerCredentials &credentials, QList<backupRestore::ContainerEndpoint> &endpoints);
    ContainerConfig installConfig(const backupRestore::ContainerEndpoint &endpoint);

    QString scriptFailureText(ErrorCode error) const;
    void failAfterServerChanges(const QString &serverId, const QString &errorMessage,
                                const QList<DockerContainer> &containersWithChangedData = {});
    void reportFailureAfterServerChanges(const QString &errorMessage);
    void startProgressStage(int fromPercent, int toPercent);
    void reportProgress(int stagePercent, const QString &message);

    static QString fileNameFromPath(const QString &path);

    ServersController *m_serversController;
    InstallController *m_installController;
    SshSession m_sshSession;
    QString m_backupDir;
    QString m_output;
    QString m_pendingLogLine;
    QString m_error;
    QString m_lastError;
    QString m_safetyBackupLocalPath;
    int m_progressStageFrom = 0;
    int m_progressStageTo = 100;
};

#endif // BACKUPCONTROLLER_H
