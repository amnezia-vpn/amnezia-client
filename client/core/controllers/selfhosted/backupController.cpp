#include "backupController.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include "platforms/android/android_controller.h"
#endif

#include "core/controllers/selfhosted/installController.h"
#include "core/controllers/serversController.h"
#include "core/utils/containers/containerUtils.h"
#include "core/utils/errorStrings.h"
#include "core/utils/networkUtilities.h"
#include "core/utils/utilities.h"

namespace
{
    // Backup file name produced by the scripts: "IP_ADDRESS - DD-MM-YYYY_HH-MM-SS.tgz"
    const char *kBackupNamePattern = "([A-Za-z0-9_]+)\\s+-\\s+(\\d{2}-\\d{2}-\\d{4})_(\\d{2}-\\d{2}-\\d{2})\\.tgz";
    const char *kRestoreCompletedMarker = "Restore completed successfully";
    const char *kSnapshotCompletedMarker = "[SNAPSHOT_DONE]";

    QString humanName(DockerContainer container)
    {
        return ContainerUtils::containerHumanNames().value(container);
    }

    QString shellQuoted(QString value)
    {
        return value.replace("'", "'\\''");
    }

    QString addressInFilename(const QString &fileName)
    {
        return QRegularExpression("^([A-Za-z0-9_]+)\\s*-\\s*\\d{2}-\\d{2}-\\d{4}_").match(fileName).captured(1);
    }

    QString quotedContainerNames(const QList<DockerContainer> &containers)
    {
        QStringList names;
        for (DockerContainer container : containers) {
            names.append(QString("    \"%1\"").arg(ContainerUtils::containerToString(container)));
        }
        return names.join('\n');
    }

    QString quotedDataPaths(const QList<DockerContainer> &containers)
    {
        QStringList entries;
        for (DockerContainer container : containers) {
            for (const QString &path : backupRestore::dataPaths(container)) {
                entries.append(QString("    \"%1:%2\"").arg(ContainerUtils::containerToString(container), path));
            }
        }
        return entries.join('\n');
    }

    QString quotedConfigArchivePaths()
    {
        QStringList paths;
        for (DockerContainer container : ContainerUtils::allContainers()) {
            const QString entry = backupRestore::configArchiveEntry(container);
            if (!entry.isEmpty()) {
                paths.append(QString("    \"%1/%2\"").arg(ContainerUtils::containerToString(container), entry));
            }
        }
        return paths.join('\n');
    }
}

BackupController::BackupController(ServersController *serversController, InstallController *installController,
                                   QObject *parent)
    : QObject(parent),
      m_serversController(serversController),
      m_installController(installController),
      m_backupDir("/var/backups/amnezia")
{
}

void BackupController::createAndDownloadBackup(const QString &serverId, bool downloadToDevice, bool deleteFromServer)
{
    const ServerCredentials credentials = m_serversController->getServerCredentials(serverId);

    QString backupFilename;
    startProgressStage(0, downloadToDevice ? 60 : 100);
    if (createBackup(serverId, backupFilename) != ErrorCode::NoError) {
        emit errorOccurred(tr("Failed to create backup: %1").arg(m_lastError));
        return;
    }

    if (!downloadToDevice) {
        emit backupCreated(backupFilename);
        return;
    }

    const QString localPath = defaultDownloadPath(backupFilename);
    startProgressStage(60, 90);
    if (downloadBackup(credentials, backupFilename, localPath) != ErrorCode::NoError) {
        emit errorOccurred(tr("Failed to download backup: %1").arg(m_lastError));
        return;
    }

    startProgressStage(90, 100);
    if (deleteFromServer && deleteBackup(credentials, backupFilename) != ErrorCode::NoError) {
        qWarning() << "Failed to delete backup from server:" << m_lastError;
    }

    emit backupDownloaded(localPath);
}

void BackupController::restoreFromBackup(const QString &serverId, const QString &localPath, bool replaceMode)
{
    using namespace backupRestore;

    const ServerCredentials credentials = m_serversController->getServerCredentials(serverId);

    m_safetyBackupLocalPath.clear();
    m_sshSession.resetConnection();
    startProgressStage(0, 5);
    reportProgress(0, tr("Preparing server..."));
    ErrorCode error = m_installController->prepareServerTools(credentials, m_sshSession);
    if (error != ErrorCode::NoError) {
        emit errorOccurred(tr("Failed to prepare server: %1").arg(errorString(error)));
        return;
    }

    QString remoteFilename;
    startProgressStage(5, 15);
    if (uploadBackup(credentials, localPath, remoteFilename) != ErrorCode::NoError) {
        emit errorOccurred(tr("Failed to upload backup: %1").arg(m_lastError));
        return;
    }

    startProgressStage(15, 20);
    reportProgress(0, tr("Reading backup..."));
    error = runHostScript(credentials, snapshotScript(m_backupDir, remoteFilename));
    if (error != ErrorCode::NoError || m_output.contains("[ERROR]") || !m_output.contains(kSnapshotCompletedMarker)) {
        emit errorOccurred(tr("Failed to read backup: %1").arg(scriptFailureText(error)));
        return;
    }
    const ServerSnapshot snapshot = parseSnapshot(m_output);

    RestoreResult result;
    QList<DockerContainer> skippedContainers;
    QList<ContainerEndpoint> archive;
    for (const ContainerEndpoint &archived : snapshot.archive) {
        if (hasArchiveData(snapshot, archived.container)) {
            archive.append(archived);
        } else {
            result.skipped.append(tr("%1: the backup has no data for it").arg(humanName(archived.container)));
        }
    }

    QList<ContainerEndpoint> installed;
    error = installedEndpoints(credentials, installed);
    if (error != ErrorCode::NoError) {
        emit errorOccurred(tr("Failed to check installed protocols: %1").arg(errorString(error)));
        return;
    }
    installed = withMissingEndpoints(installed, snapshot.running);

    RestorePlan plan = buildRestorePlan(archive, installed, snapshot.stopped, replaceMode);
    if (plan.isEmpty()) {
        emit errorOccurred(tr("Nothing was restored from the backup"));
        return;
    }

    const auto skipBusyPort = [&](const ContainerEndpoint &endpoint) {
        skippedContainers.append(endpoint.container);
        result.skipped.append(tr("%1: port %2 is busy").arg(humanName(endpoint.container)).arg(endpoint.port));
    };

    const QList<ContainerEndpoint> requestedInstalls = plan.toInstall;
    for (const ContainerEndpoint &endpoint : requestedInstalls) {
        if (!isInstallable(endpoint)) {
            cancelInstall(plan, endpoint.container);
            skippedContainers.append(endpoint.container);
            result.skipped.append(
                    tr("%1: the backup has no settings to install it").arg(humanName(endpoint.container)));
        }
    }
    if (plan.isEmpty()) {
        emit errorOccurred(
                QStringLiteral("%1\n%2").arg(tr("Nothing was restored from the backup"), result.skipped.join('\n')));
        return;
    }

    startProgressStage(20, 25);
    reportProgress(0, tr("Checking ports..."));
    ErrorCode portCheckError = ErrorCode::NoError;
    const QList<ContainerEndpoint> busyEndpoints =
            cancelInstallsWithBusyPorts(plan, installed, [&](const ContainerEndpoint &endpoint) {
                if (portCheckError != ErrorCode::NoError) {
                    return false;
                }
                const ErrorCode checkError = m_installController->checkPortAvailable(
                        credentials, endpoint.container, installConfig(portCheckEndpoint(endpoint)), m_sshSession);
                if (checkError == ErrorCode::ServerPortAlreadyAllocatedError) {
                    return true;
                }
                portCheckError = checkError;
                return false;
            });
    if (portCheckError != ErrorCode::NoError) {
        emit errorOccurred(tr("Failed to check ports: %1").arg(errorString(portCheckError)));
        return;
    }
    for (const ContainerEndpoint &endpoint : busyEndpoints) {
        skipBusyPort(endpoint);
    }
    if (plan.isEmpty()) {
        emit errorOccurred(tr("Nothing was restored from the backup: the required ports are busy"));
        return;
    }

    QString safetyBackupFilename;
    if (replaceMode && destroysBackupableData(plan)) {
        startProgressStage(25, 35);
        reportProgress(0, tr("Saving current server state..."));
        if (createBackup(serverId, safetyBackupFilename) != ErrorCode::NoError) {
            emit errorOccurred(tr("Failed to save current server state: %1").arg(m_lastError));
            return;
        }
        const QString safetyBackupLocalPath = defaultDownloadPath(safetyBackupFilename);
        startProgressStage(35, 45);
        if (downloadBackup(credentials, safetyBackupFilename, safetyBackupLocalPath) != ErrorCode::NoError) {
            const QString downloadError = m_lastError;
            deleteBackup(credentials, safetyBackupFilename);
            emit errorOccurred(tr("Failed to save current server state: %1").arg(downloadError));
            return;
        }
        m_safetyBackupLocalPath = safetyBackupLocalPath;
    }

    const DockerContainer previousDefaultContainer = m_serversController->getDefaultContainer(serverId);

    startProgressStage(45, 50);
    for (int i = 0; i < plan.toRemove.size(); ++i) {
        const DockerContainer container = plan.toRemove.at(i);
        reportProgress(100 * i / plan.toRemove.size(), tr("Removing %1...").arg(humanName(container)));
        error = m_installController->removeContainer(serverId, container);
        if (error != ErrorCode::NoError) {
            failAfterServerChanges(serverId, tr("Failed to remove %1: %2").arg(humanName(container), errorString(error)));
            return;
        }
    }

    QList<DockerContainer> restoredContainers = plan.toClear;
    startProgressStage(50, 80);
    for (int i = 0; i < plan.toInstall.size(); ++i) {
        const ContainerEndpoint &endpoint = plan.toInstall.at(i);
        reportProgress(
                100 * i / plan.toInstall.size(),
                tr("Installing %1 (%2/%3)...").arg(humanName(endpoint.container)).arg(i + 1).arg(plan.toInstall.size()));

        ContainerConfig config = installConfig(endpoint);
        error = m_installController->setupContainer(credentials, endpoint.container, config);
        if (error == ErrorCode::ServerPortAlreadyAllocatedError) {
            skipBusyPort(endpoint);
            continue;
        }
        if (error != ErrorCode::NoError) {
            skippedContainers.append(endpoint.container);
            result.skipped.append(
                    tr("%1: installation failed (%2)").arg(humanName(endpoint.container), errorString(error)));
            continue;
        }
        restoredContainers.append(endpoint.container);
    }
    if (restoredContainers.isEmpty()) {
        failAfterServerChanges(serverId, QStringLiteral("%1\n%2").arg(tr("Nothing was restored from the backup"),
                                                                      result.skipped.join('\n')));
        return;
    }

    // The session idles while containers are installed and libssh does not notice a dropped connection
    m_sshSession.resetConnection();
    startProgressStage(80, 92);
    error = runHostScript(credentials, restoreScript(m_backupDir, remoteFilename, restoredContainers));
    if (error != ErrorCode::NoError || !m_output.contains(kRestoreCompletedMarker)) {
        failAfterServerChanges(serverId, tr("Failed to restore backup: %1").arg(scriptFailureText(error)),
                               restoredContainers);
        return;
    }

    startProgressStage(92, 97);
    reportProgress(0, tr("Updating server state..."));
    m_installController->forgetContainers(serverId, restoredContainers);
    error = m_installController->scanServerForInstalledContainers(serverId);
    if (error != ErrorCode::NoError) {
        reportFailureAfterServerChanges(tr("Failed to update server state: %1").arg(errorString(error)));
        return;
    }
    if (restoredContainers.contains(previousDefaultContainer)) {
        m_serversController->setDefaultContainer(serverId, previousDefaultContainer);
    }

    for (DockerContainer container : std::as_const(restoredContainers)) {
        result.restored.append(humanName(container));
    }
    for (DockerContainer container : std::as_const(plan.toRemove)) {
        if (!restoredContainers.contains(container)) {
            result.removed.append(humanName(container));
        }
    }
    for (const ContainerEndpoint &archived : std::as_const(archive)) {
        if (plan.untouched.contains(archived.container) && !skippedContainers.contains(archived.container)) {
            result.skipped.append(tr("%1: already installed").arg(humanName(archived.container)));
        }
    }
    for (const QString &name : snapshot.skippedArchiveNames) {
        result.skipped.append(tr("%1: no longer supported").arg(name));
    }
    result.serverAddressChanged = isBackupFromAnotherAddress(localPath, credentials.hostName);

    if (!m_safetyBackupLocalPath.isEmpty()) {
        startProgressStage(97, 99);
        if (deleteBackup(credentials, safetyBackupFilename) != ErrorCode::NoError) {
            qWarning() << "Failed to delete safety backup from server:" << m_lastError;
        }
        if (!QFile::remove(m_safetyBackupLocalPath)) {
            qWarning() << "Failed to delete local safety backup";
        }
    }

    startProgressStage(0, 100);
    reportProgress(100, tr("Backup restored successfully"));
    emit restoreFinished(result);
}

ContainerConfig BackupController::installConfig(const backupRestore::ContainerEndpoint &endpoint)
{
    ContainerConfig config =
            m_installController->generateConfig(endpoint.container, endpoint.port, endpoint.transportProto);
    backupRestore::applyInstallSettings(endpoint, config);
    return config;
}

QString BackupController::scriptFailureText(ErrorCode error) const
{
    if (!m_error.trimmed().isEmpty()) {
        return m_error.trimmed();
    }
    if (error != ErrorCode::NoError) {
        return errorString(error);
    }
    return m_output.trimmed().right(300);
}

void BackupController::failAfterServerChanges(const QString &serverId, const QString &errorMessage,
                                              const QList<DockerContainer> &containersWithChangedData)
{
    m_installController->forgetContainers(serverId, containersWithChangedData);
    m_installController->scanServerForInstalledContainers(serverId);
    reportFailureAfterServerChanges(errorMessage);
}

void BackupController::startProgressStage(int fromPercent, int toPercent)
{
    m_progressStageFrom = fromPercent;
    m_progressStageTo = toPercent;
}

void BackupController::reportProgress(int stagePercent, const QString &message)
{
    emit progressChanged(m_progressStageFrom + (m_progressStageTo - m_progressStageFrom) * stagePercent / 100, message);
}

void BackupController::reportFailureAfterServerChanges(const QString &errorMessage)
{
    if (m_safetyBackupLocalPath.isEmpty()) {
        emit errorOccurred(errorMessage);
        return;
    }
    emit safetyBackupKept(m_safetyBackupLocalPath);
    emit errorOccurred(QStringLiteral("%1\n%2").arg(
            errorMessage, tr("The previous server state is saved to %1").arg(m_safetyBackupLocalPath)));
}

ErrorCode BackupController::createBackup(const QString &serverId, QString &backupFilename)
{
    const ServerCredentials credentials = m_serversController->getServerCredentials(serverId);

    m_sshSession.resetConnection();
    reportProgress(0, tr("Starting backup creation..."));

    QList<backupRestore::ContainerEndpoint> installed;
    ErrorCode error = installedEndpoints(credentials, installed);
    if (error != ErrorCode::NoError) {
        m_lastError = errorString(error);
        return error;
    }

    error = runHostScript(credentials, stoppedContainersScript());
    if (error != ErrorCode::NoError || !m_output.contains(kSnapshotCompletedMarker)) {
        m_lastError = tr("Failed to check installed protocols: %1").arg(scriptFailureText(error));
        return error != ErrorCode::NoError ? error : ErrorCode::InternalError;
    }

    QList<DockerContainer> stopped = backupRestore::parseSnapshot(m_output).stopped;
    for (const backupRestore::ContainerEndpoint &endpoint : installed) {
        stopped.removeAll(endpoint.container);
    }
    installed.append(backupRestore::stoppedEndpoints(stopped, m_serversController->getServerContainersMap(serverId)));

    QList<backupRestore::ContainerEndpoint> containers;
    for (const backupRestore::ContainerEndpoint &endpoint : installed) {
        if (backupRestore::isBackupable(endpoint.container)) {
            containers.append(endpoint);
        }
    }
    if (containers.isEmpty()) {
        m_lastError = tr("No protocols to back up on the server");
        return ErrorCode::InternalError;
    }

    return runBackupScript(credentials, backupScript(m_backupDir, ipForFilename(credentials.hostName), containers),
                           backupFilename);
}

ErrorCode BackupController::runBackupScript(const ServerCredentials &credentials, const QString &script,
                                            QString &backupFilename)
{
    ErrorCode error = runHostScript(credentials, script);
    if (error != ErrorCode::NoError) {
        m_lastError = m_error.isEmpty() ? errorString(error) : m_error;
        return error;
    }

    backupFilename = backupFilenameFromOutput(m_output);
    if (backupFilename.isEmpty()) {
        m_lastError = tr("Failed to parse backup filename from output: %1").arg(m_output.left(200));
        return ErrorCode::InternalError;
    }

    reportProgress(100, tr("Backup created successfully"));
    return ErrorCode::NoError;
}

ErrorCode BackupController::downloadBackup(const ServerCredentials &credentials, const QString &backupFilename,
                                           const QString &localPath)
{
    if (backupFilename.isEmpty()) {
        m_lastError = tr("Backup filename is empty");
        return ErrorCode::InternalError;
    }

    reportProgress(0, tr("Downloading backup..."));

    QDir localDir = QFileInfo(localPath).dir();
    if (!localDir.exists() && !localDir.mkpath(".")) {
        m_lastError = tr("Failed to create local directory: %1").arg(localDir.path());
        return ErrorCode::InternalError;
    }

    libssh::Client sshClient;
    ErrorCode error = sshClient.connectToHost(credentials);
    if (error == ErrorCode::NoError) {
        error = sshClient.scpFileDownload(QString("%1/%2").arg(m_backupDir, backupFilename), localPath);
        sshClient.disconnectFromHost();
    }

    if (error != ErrorCode::NoError) {
        m_lastError = errorString(error);
        return error;
    }

    reportProgress(100, tr("Backup downloaded successfully"));
    return ErrorCode::NoError;
}

ErrorCode BackupController::uploadBackup(const ServerCredentials &credentials, const QString &localPath,
                                         QString &remoteFilename)
{
    QByteArray data;
    ErrorCode error = readLocalFile(localPath, data);
    if (error != ErrorCode::NoError) {
        return error;
    }

    QString filename = fileNameFromPath(localPath);
    if (filename.isEmpty()) {
        filename = "backup.tgz";
    }
    // libssh passes the scp path to the remote shell verbatim, spaces would split the argument
    filename.replace(' ', '_');

    reportProgress(0, tr("Uploading backup..."));

    // The backup directory is root-owned, so upload to /tmp first and move with sudo
    const QString tmpRemotePath = QString("/tmp/amnezia_restore_%1.tgz").arg(Utils::getRandomString(8));

    error = m_sshSession.uploadFileToHost(credentials, data, tmpRemotePath);
    if (error != ErrorCode::NoError) {
        m_lastError = errorString(error);
        return error;
    }

    error = runHostScript(credentials, uploadedBackupMoveScript(m_backupDir, tmpRemotePath, filename));
    if (error != ErrorCode::NoError) {
        const QString moveError = m_error;
        runHostScript(credentials, QString("rm -f '%1'").arg(shellQuoted(tmpRemotePath)));
        m_lastError = moveError.isEmpty() ? errorString(error) : moveError;
        return error;
    }

    remoteFilename = filename;
    reportProgress(100, tr("Backup uploaded successfully"));
    return ErrorCode::NoError;
}

ErrorCode BackupController::deleteBackup(const ServerCredentials &credentials, const QString &backupFilename)
{
    reportProgress(0, tr("Deleting backup..."));

    ErrorCode error =
            runHostScript(credentials, QString("sudo rm -f '%1/%2'").arg(m_backupDir, shellQuoted(backupFilename)));
    if (error != ErrorCode::NoError) {
        m_lastError = m_error.isEmpty() ? errorString(error) : m_error;
        return error;
    }

    reportProgress(100, tr("Backup deleted"));
    return ErrorCode::NoError;
}

BackupController::BackupFileInfo BackupController::backupFileInfo(const QString &backupFilePath)
{
    BackupFileInfo info;
    info.fileName = fileNameFromPath(backupFilePath);
    if (info.fileName.isEmpty()) {
        info.fileName = "backup.tgz";
    }

    QString address = addressInFilename(info.fileName);
    if (QRegularExpression("^\\d+(_\\d+){3}$").match(address).hasMatch()) {
        info.serverIp = address.replace('_', '.');
    }
    return info;
}

bool BackupController::isBackupFromAnotherAddress(const QString &backupFilePath, const QString &hostName)
{
    const QString backupAddress = addressInFilename(backupFileInfo(backupFilePath).fileName);
    return !backupAddress.isEmpty() && backupAddress != ipForFilename(hostName);
}

QString BackupController::backupFilenameFromOutput(const QString &scriptOutput)
{
    return QRegularExpression(kBackupNamePattern).match(scriptOutput).captured(0);
}

QString BackupController::uploadedBackupMoveScript(const QString &backupDir, const QString &tmpRemotePath,
                                                   const QString &filename)
{
    return QString("mkdir -p '%1' && mv '%2' '%1/%3'")
            .arg(shellQuoted(backupDir), shellQuoted(tmpRemotePath), shellQuoted(filename));
}

QString BackupController::defaultDownloadPath(const QString &backupFilename)
{
#ifdef Q_OS_ANDROID
    QJniObject mediaDir = QJniObject::callStaticObjectMethod(
            "android/os/Environment", "getExternalStoragePublicDirectory", "(Ljava/lang/String;)Ljava/io/File;",
            QJniObject::getStaticObjectField("android/os/Environment", "DIRECTORY_DOWNLOADS", "Ljava/lang/String;")
                    .object());
    const QString downloadsPath = mediaDir.callObjectMethod("getAbsolutePath", "()Ljava/lang/String;").toString();
    return QDir(downloadsPath).filePath(backupFilename);
#elif defined(Q_OS_IOS)
    return QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(backupFilename);
#else
    QString documentsPath = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (documentsPath.isEmpty()) {
        documentsPath = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    }
    return QDir(documentsPath).filePath(backupFilename);
#endif
}

QStringList BackupController::loggableLines(QString &pending, const QString &chunk)
{
    pending += chunk;
    QStringList lines = pending.split('\n');
    pending = lines.takeLast();
    lines.removeIf([](const QString &line) { return line.startsWith("[MANIFEST]"); });
    return lines;
}

ErrorCode BackupController::runHostScript(const ServerCredentials &credentials, const QString &script)
{
    m_output.clear();
    m_error.clear();
    m_pendingLogLine.clear();

    const QString fileName = "/tmp/amnezia_" + Utils::getRandomString(16) + ".sh";
    ErrorCode error = m_sshSession.uploadFileToHost(credentials, script.toUtf8(), fileName);
    if (error != ErrorCode::NoError) {
        return error;
    }

    auto onStdOut = [this](const QString &data, libssh::Client &) -> ErrorCode {
        m_output += data;
        for (const QString &line : loggableLines(m_pendingLogLine, data)) {
            qDebug().noquote() << "[BACKUP]" << line;
        }

        if (data.contains("Starting backup")) {
            reportProgress(10, tr("Starting backup..."));
        } else if (data.contains("Backing up")) {
            reportProgress(50, tr("Backing up containers..."));
        } else if (data.contains("Backup created")) {
            reportProgress(90, tr("Finalizing..."));
        } else if (data.contains("Starting restore")) {
            reportProgress(10, tr("Starting restore..."));
        } else if (data.contains("Restoring")) {
            reportProgress(50, tr("Restoring containers..."));
        } else if (data.contains(kRestoreCompletedMarker)) {
            reportProgress(90, tr("Finalizing restore..."));
        }
        return ErrorCode::NoError;
    };

    auto onStdErr = [this](const QString &data, libssh::Client &) -> ErrorCode {
        m_error += data;
        qDebug().noquote() << "[BACKUP ERROR]" << data;
        return ErrorCode::NoError;
    };

    error = m_sshSession.runScript(credentials, QString("sudo bash %1").arg(fileName), onStdOut, onStdErr);
    m_sshSession.runScript(credentials, QString("sudo rm -f %1").arg(fileName));
    for (const QString &line : loggableLines(m_pendingLogLine, "\n")) {
        qDebug().noquote() << "[BACKUP]" << line;
    }
    return error;
}

ErrorCode BackupController::installedEndpoints(const ServerCredentials &credentials,
                                               QList<backupRestore::ContainerEndpoint> &endpoints)
{
    QMap<DockerContainer, ContainerConfig> installed;
    const ErrorCode error = m_installController->getAlreadyInstalledContainers(credentials, installed, m_sshSession, true);
    if (error != ErrorCode::NoError) {
        return error;
    }

    for (auto it = installed.cbegin(); it != installed.cend(); ++it) {
        endpoints.append(backupRestore::endpointFromConfig(it.key(), it.value()));
    }
    return ErrorCode::NoError;
}

ErrorCode BackupController::readLocalFile(const QString &localPath, QByteArray &data)
{
#ifdef Q_OS_ANDROID
    if (localPath.startsWith("content://")) {
        const int fd = AndroidController::instance()->getFd(localPath);
        if (fd < 0) {
            m_lastError = tr("Failed to read backup file from Android storage");
            return ErrorCode::ReadError;
        }

        QFile file;
        const bool opened = file.open(fd, QIODevice::ReadOnly);
        if (opened) {
            data = file.readAll();
        }
        AndroidController::instance()->closeFd();

        if (!opened) {
            m_lastError = tr("Failed to read backup file from Android storage");
            return ErrorCode::ReadError;
        }
        return ErrorCode::NoError;
    }
#endif

    QFileInfo fileInfo(localPath);
    if (!fileInfo.exists() || !fileInfo.isFile()) {
        m_lastError = tr("Local file does not exist: %1").arg(localPath);
        return ErrorCode::InternalError;
    }

    QFile file(localPath);
    if (!file.open(QIODevice::ReadOnly)) {
        m_lastError = tr("Failed to read backup file: %1").arg(localPath);
        return ErrorCode::ReadError;
    }
    data = file.readAll();
    return ErrorCode::NoError;
}

QString BackupController::fileNameFromPath(const QString &path)
{
    QString fileName;

#ifdef Q_OS_ANDROID
    if (path.startsWith("content://")) {
        fileName = AndroidController::instance()->getFileName(path);
    }
#endif

    if (fileName.isEmpty()) {
        fileName = QFileInfo(path).fileName();
    }

    if (fileName.isEmpty()) {
        const QString localPath = path.startsWith("file://") ? QUrl(path).toLocalFile() : path;
        const QStringList parts = localPath.split('/');
        if (!parts.isEmpty()) {
            fileName = QUrl::fromPercentEncoding(parts.last().toUtf8());
        }
    }

    return fileName;
}

QString BackupController::ipForFilename(const QString &hostName)
{
    QString serverIp = NetworkUtilities::getIPAddress(hostName);
    if (serverIp.isEmpty()) {
        serverIp = hostName;
    }
    return serverIp.replace(QRegularExpression("[^A-Za-z0-9]"), "_");
}

QString BackupController::backupScript(const QString &backupDir, const QString &ipAddress,
                                       const QList<backupRestore::ContainerEndpoint> &containers)
{
    QList<DockerContainer> backedUpContainers;
    for (const backupRestore::ContainerEndpoint &endpoint : containers) {
        backedUpContainers.append(endpoint.container);
    }

    return QString(R"(
#!/bin/bash
set -e

BACKUP_DIR=%1
IP_ADDRESS='%2'
DATE=$(date +%d-%m-%Y)
TIME=$(date +%H-%M-%S)
BACKUP_FILENAME="$IP_ADDRESS - ${DATE}_${TIME}.tgz"
BACKUP_SUBDIR="$BACKUP_DIR/backup_temp_$$"
trap 'rm -rf "$BACKUP_SUBDIR"' EXIT

echo "[INFO] Starting backup..."

mkdir -p "$BACKUP_SUBDIR"

cat > "$BACKUP_SUBDIR/manifest.txt" <<'AMNEZIA_MANIFEST'
%3AMNEZIA_MANIFEST

CONTAINERS=(
%4
)

DATA_PATHS=(
%5
)

for container in "${CONTAINERS[@]}"; do
    echo "[INFO] Backing up $container..."
    mkdir -p "$BACKUP_SUBDIR/$container"
    sudo docker inspect "$container" > "$BACKUP_SUBDIR/$container/container_inspect.json"
done

for entry in "${DATA_PATHS[@]}"; do
    container="${entry%%:*}"
    sudo docker cp -a "$container:${entry#*:}" "$BACKUP_SUBDIR/$container/"
done

tar --numeric-owner -czf "$BACKUP_DIR/$BACKUP_FILENAME" -C "$BACKUP_SUBDIR" .

echo "[INFO] Backup created: $BACKUP_FILENAME"
)")
            .arg(backupDir, ipAddress, backupRestore::manifestText(containers),
                 quotedContainerNames(backedUpContainers), quotedDataPaths(backedUpContainers));
}

QString BackupController::stoppedContainersScript()
{
    return QStringLiteral(R"(
RUNNING=$(sudo docker ps --format '{{.Names}}') || exit 1
ALL=$(sudo docker ps -a --format '{{.Names}}') || exit 1
echo "$ALL" | grep '^amnezia-' | while read -r name; do
    if ! echo "$RUNNING" | grep -qx "$name"; then
        echo "[STOPPED] $name"
    fi
done

echo "[SNAPSHOT_DONE]"
)");
}

QString BackupController::snapshotScript(const QString &backupDir, const QString &backupFilename)
{
    return QString(R"(
#!/bin/bash

BACKUP_PATH=%1/'%2'

if [ ! -f "$BACKUP_PATH" ]; then
    echo "[ERROR] Backup file not found"
    exit 1
fi

if ! ENTRIES=$(tar -tzf "$BACKUP_PATH" 2>/dev/null); then
    echo "[ERROR] Failed to extract backup archive"
    exit 1
fi

NAMES=$(echo "$ENTRIES" | sed -E 's#^\./##')
TOP_LEVEL=$(echo "$NAMES" | cut -d/ -f1 | grep -vE '^(\..*)?$' | sort -u)
TOP_LEVEL_COUNT=$(echo "$TOP_LEVEL" | wc -l)
WRAPPER=""
if [ "$TOP_LEVEL_COUNT" -eq 1 ] && [[ "$TOP_LEVEL" != amnezia-* ]] && [ "$TOP_LEVEL" != manifest.txt ]; then
    WRAPPER="$TOP_LEVEL/"
    NAMES=$(echo "$NAMES" | awk -v w="$WRAPPER" 'index($0, w) == 1 { print substr($0, length(w) + 1) }')
fi

MANIFEST_ENTRY=$(echo "$ENTRIES" | awk -v m="${WRAPPER}manifest.txt" '$0 == m || $0 == "./" m { print; exit }')
if [ -n "$MANIFEST_ENTRY" ]; then
    tar -xzOf "$BACKUP_PATH" "$MANIFEST_ENTRY" | sed 's/^/[MANIFEST] /'
else
    echo "$NAMES" | sed -nE 's#^(amnezia-[^/]+)/amnezia/.*#\1#p' | sort -u | sed 's/^/[MANIFEST] /'
fi
echo "$NAMES" | sed -nE 's#^(amnezia-[^/]+)/([^/]+)(/.*)?$#[DATA] \1 \2#p' | sort -u

CONFIG_FILES=(
%3
)
for file in "${CONFIG_FILES[@]}"; do
    if echo "$NAMES" | grep -qxF "$file"; then
        echo "[DATA] ${file%%/*} ${file#*/}"
    fi
done
echo

PUBLISHED=$(sudo docker ps --format '{{.Names}} {{.Ports}}') || exit 1
echo "$PUBLISHED" | sed -nE -e 's#^(amnezia-[^ ]+) .*:([0-9]+)->[0-9]+/(tcp|udp).*#[RUNNING] \1 \2 \3#p' -e t \
    -e 's#^(amnezia-[^ ]+).*#[RUNNING] \1#p'

%4
)")
            .arg(backupDir, shellQuoted(backupFilename), quotedConfigArchivePaths(), stoppedContainersScript().trimmed());
}

QString BackupController::restoreScript(const QString &backupDir, const QString &backupFilename,
                                        const QList<DockerContainer> &containers)
{
    return QString(R"(
#!/bin/bash
set -e

BACKUP_PATH=%1/'%2'
TEMP_DIR="/tmp/amnezia_restore_$$"
trap 'rm -rf "$TEMP_DIR"' EXIT

CONTAINERS=(
%3
)

DATA_PATHS=(
%4
)

echo "[INFO] Starting restore..."

if [ ! -f "$BACKUP_PATH" ]; then
    echo "[ERROR] Backup file not found"
    exit 1
fi

mkdir -p "$TEMP_DIR"
if ! tar --numeric-owner -xzf "$BACKUP_PATH" -C "$TEMP_DIR"; then
    echo "[ERROR] Failed to extract backup archive"
    exit 1
fi

BACKUP_SUBDIR="$TEMP_DIR"
if ! ls -d "$TEMP_DIR"/amnezia-* >/dev/null 2>&1; then
    WRAPPERS=$(find "$TEMP_DIR" -mindepth 1 -maxdepth 1 -type d ! -name '.*')
    WRAPPERS_COUNT=$(echo "$WRAPPERS" | sed '/^$/d' | wc -l)
    if [ "$WRAPPERS_COUNT" -eq 1 ]; then
        BACKUP_SUBDIR="$WRAPPERS"
    fi
fi

for entry in "${DATA_PATHS[@]}"; do
    container="${entry%%:*}"
    path="${entry#*:}"
    if [ ! -e "$BACKUP_SUBDIR/$container/${path##*/}" ]; then
        echo "[ERROR] No data for $container in the backup"
        exit 1
    fi
    if ! sudo docker exec "$container" sh -c 'command -v find' >/dev/null; then
        echo "[ERROR] Cannot clear old data in $container: find is not available"
        exit 1
    fi
done

for container in "${CONTAINERS[@]}"; do
    HAS_PATHS=0
    echo "[INFO] Restoring $container..."
    for entry in "${DATA_PATHS[@]}"; do
        [ "${entry%%:*}" = "$container" ] || continue
        HAS_PATHS=1
        path="${entry#*:}"
        source="$BACKUP_SUBDIR/$container/${path##*/}"
        if [ -d "$source" ]; then
            sudo docker exec "$container" find "$path" -mindepth 1 \( -type f -o -type l \) -delete
            sudo docker cp -a "$source/." "$container:$path/"
        else
            sudo docker cp -a "$source" "$container:$path"
        fi
    done
    if [ "$HAS_PATHS" = 1 ]; then
        sudo docker restart "$container"
    fi
    echo "[INFO] $container restored"
done

echo "[INFO] Restore completed successfully"
)")
            .arg(backupDir, shellQuoted(backupFilename), quotedContainerNames(containers), quotedDataPaths(containers));
}
