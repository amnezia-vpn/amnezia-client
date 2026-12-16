#include "backupUiController.h"

#include "core/controllers/serversController.h"
#include "ui/controllers/serversUiController.h"
#ifdef Q_OS_IOS
#include "platforms/ios/ios_controller.h"
#endif

BackupUiController::BackupUiController(BackupController *backupController, ServersController *serversController,
                                       ServersUiController *serversUiController, QObject *parent)
    : QObject(parent),
      m_backupController(backupController),
      m_serversController(serversController),
      m_serversUiController(serversUiController)
{
    connect(m_backupController, &BackupController::backupCreated, this, &BackupUiController::backupCreated);
    connect(m_backupController, &BackupController::backupDownloaded, this, &BackupUiController::onBackupDownloaded);
    connect(m_backupController, &BackupController::restoreFinished, this, &BackupUiController::onRestoreFinished);
#ifdef Q_OS_IOS
    connect(m_backupController, &BackupController::safetyBackupKept, this,
            [](const QString &localPath) { IosController::Instance()->shareText(QStringList { localPath }); });
#endif
    connect(m_backupController, &BackupController::progressChanged, this, &BackupUiController::progressChanged);
    connect(m_backupController, &BackupController::errorOccurred, this, &BackupUiController::errorOccurred);
}

void BackupUiController::createBackupWithDownload(bool downloadToDevice, bool deleteFromServer)
{
    const QString serverId = targetServerId(false);
    if (!serverId.isEmpty()) {
        m_backupController->createAndDownloadBackup(serverId, downloadToDevice, deleteFromServer);
    }
}

void BackupUiController::startRestore(const QString &backupFilePath, bool replaceMode)
{
    const QString serverId = targetServerId(true);
    if (!serverId.isEmpty()) {
        m_backupController->restoreFromBackup(serverId, backupFilePath, replaceMode);
    }
}

void BackupUiController::removeProcessedServerWithoutContainers()
{
    const QString serverId = m_serversUiController->getProcessedServerId();
    if (m_serversController->indexOfServerId(serverId) >= 0 && !m_serversController->hasInstalledContainers(serverId)) {
        m_serversController->removeServer(serverId);
    }
}

QVariantMap BackupUiController::getBackupFileInfo(const QString &backupFilePath)
{
    const BackupController::BackupFileInfo info = BackupController::backupFileInfo(backupFilePath);
    return { { "fileName", info.fileName }, { "serverIp", info.serverIp } };
}

void BackupUiController::onBackupDownloaded(const QString &localPath)
{
#ifdef Q_OS_IOS
    IosController::Instance()->shareText(QStringList { localPath });
#endif
    emit backupDownloaded(localPath);
}

void BackupUiController::onRestoreFinished(const BackupController::RestoreResult &result)
{
    emit restoreFinished({ { "restored", result.restored },
                           { "removed", result.removed },
                           { "skipped", result.skipped },
                           { "serverAddressChanged", result.serverAddressChanged } });
}

QString BackupUiController::targetServerId(bool fallbackToDefault)
{
    QString serverId = m_serversUiController->getProcessedServerId();
    if (m_serversController->indexOfServerId(serverId) < 0 && fallbackToDefault) {
        serverId = m_serversController->getDefaultServerId();
    }

    if (m_serversController->indexOfServerId(serverId) < 0) {
        emit errorOccurred(tr("No server selected"));
        return QString();
    }
    return serverId;
}
