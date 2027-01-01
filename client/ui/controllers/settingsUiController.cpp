#include "settingsUiController.h"

#include <QDebug>
#include <QStandardPaths>
#include <QOperatingSystemVersion>
#include <QFile>

#include "core/utils/errorCodes.h"
#include "core/utils/routeModes.h"
#include "core/utils/commonStructs.h"
#include "core/controllers/logsController.h"
#include "systemController.h"
#include "amneziaApplication.h"
#include "version.h"
#ifdef Q_OS_ANDROID
    #include "platforms/android/android_controller.h"
#endif

#if defined(Q_OS_IOS) || defined(MACOS_NE)
    #include "core/utils/swiftBridge.h"
#endif

SettingsUiController::SettingsUiController(SettingsController* settingsController,
                                         ServersController* serversController,
                                         QObject *parent)
    : QObject(parent),
      m_settingsController(settingsController),
      m_serversController(serversController)
{
#ifdef Q_OS_ANDROID
    connect(AndroidController::instance(), &AndroidController::notificationStateChanged, this, &SettingsUiController::onNotificationStateChanged);
    connect(AndroidController::instance(), &AndroidController::activityPaused, this, &SettingsUiController::activityPaused);
    connect(AndroidController::instance(), &AndroidController::activityResumed, this, &SettingsUiController::activityResumed);
#endif

    m_settingsController->checkIfNeedDisableLogs();
    if (m_settingsController->isDevGatewayEnv()) {
        m_settingsController->enableDevMode();
    }
}

void SettingsUiController::toggleAmneziaDns(bool enable)
{
    m_settingsController->toggleAmneziaDns(enable);
    emit amneziaDnsToggled(enable);
}

bool SettingsUiController::isAmneziaDnsEnabled()
{
    return m_settingsController->isAmneziaDnsEnabled();
}

QString SettingsUiController::getPrimaryDns()
{
    return m_settingsController->getPrimaryDns();
}

void SettingsUiController::setPrimaryDns(const QString &dns)
{
    m_settingsController->setPrimaryDns(dns);
    emit primaryDnsChanged();
}

QString SettingsUiController::getSecondaryDns()
{
    return m_settingsController->getSecondaryDns();
}

void SettingsUiController::setSecondaryDns(const QString &dns)
{
    m_settingsController->setSecondaryDns(dns);
    emit secondaryDnsChanged();
}

bool SettingsUiController::isLoggingEnabled()
{
    return m_settingsController->isLoggingEnabled();
}

void SettingsUiController::toggleLogging(bool enable)
{
    m_settingsController->toggleLogging(enable);
    if (enable == true) {
        qInfo().noquote() << QString("Logging has enabled on %1 version %2 %3").arg(APPLICATION_NAME, APP_VERSION, GIT_COMMIT_HASH);
        qInfo().noquote() << QString("%1 (%2)").arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture());
    }
    emit loggingStateChanged();
}

void SettingsUiController::exportLogsFile(const QString &fileName)
{
    if (!SystemController::saveFile(fileName, LogsController::readAll(LogsController::Stream::App))) {
        qInfo() << "SettingsUiController::exportLogsFile: save or share was cancelled or failed";
    }
}

void SettingsUiController::clearLogs()
{
    m_settingsController->clearLogs();

    qInfo().noquote() << QString("Started %1 version %2 %3").arg(APPLICATION_NAME, APP_VERSION, GIT_COMMIT_HASH);
    qInfo().noquote() << QString("%1 (%2)").arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture());
    qInfo().noquote() << QString("SSL backend: %1").arg(QSslSocket::sslLibraryVersionString());
}

void SettingsUiController::backupAppConfig(const QString &fileName)
{
    QByteArray data = m_settingsController->backupAppConfig();
    if (!SystemController::saveFile(fileName, data)) {
        qInfo() << "SettingsUiController::backupAppConfig: save or share was cancelled or failed";
    }
}

void SettingsUiController::restoreAppConfig(const QString &fileName)
{
    QByteArray data;

    if (!SystemController::readFile(fileName, data)) {
        emit errorOccurred(ErrorCode::OpenError);
        return;
    }

    restoreAppConfigFromData(data);
}

void SettingsUiController::restoreAppConfigFromData(const QByteArray &data)
{
    ErrorCode errorCode = m_settingsController->restoreAppConfigFromData(data);
    if (errorCode == ErrorCode::NoError) {
        emit appLanguageChanged();

        bool amneziaDnsEnabled = m_settingsController->isAmneziaDnsEnabled();
        emit amneziaDnsToggled(amneziaDnsEnabled);

        emit restoreBackupFinished();
        emit autoStartChanged();
        emit startMinimizedChanged();

        if (m_settingsController->unsupportedFormatConfigsSkippedCount() > 0) {
            emit errorOccurred(ErrorCode::RestoreBackupUnsupportedConfigsSkipped);
        }
    } else {
        emit errorOccurred(errorCode);
    }
}

QString SettingsUiController::getAppVersion()
{
    return m_settingsController->getAppVersion();
}

void SettingsUiController::clearSettings()
{
    m_settingsController->clearSettings();
    emit autoStartChanged();
    emit startMinimizedChanged();
    emit resetLanguageToSystem();

    emit changeSettingsFinished(tr("All settings have been reset to default values"));

#if defined(Q_OS_IOS) || defined(MACOS_NE)
    SWIFT_BRIDGE_NAMESPACE::clearSettings();
#endif
}

bool SettingsUiController::isAutoConnectEnabled()
{
    return m_settingsController->isAutoConnectEnabled();
}

void SettingsUiController::toggleAutoConnect(bool enable)
{
    m_settingsController->toggleAutoConnect(enable);
}

bool SettingsUiController::isAutoStartEnabled()
{
    return m_settingsController->isAutoStartEnabled();
}

void SettingsUiController::toggleAutoStart(bool enable)
{
    m_settingsController->toggleAutoStart(enable);
    emit autoStartChanged();
    emit startMinimizedChanged();
}

bool SettingsUiController::isStartMinimizedEnabled()
{
    return m_settingsController->isStartMinimizedEnabled();
}

void SettingsUiController::toggleStartMinimized(bool enable)
{
    m_settingsController->toggleStartMinimized(enable);
    emit startMinimizedChanged();
}

bool SettingsUiController::isScreenshotsEnabled()
{
    return m_settingsController->isScreenshotsEnabled();
}

void SettingsUiController::toggleScreenshotsEnabled(bool enable)
{
    m_settingsController->toggleScreenshotsEnabled(enable);
}

bool SettingsUiController::isNewsNotificationsEnabled()
{
    return m_settingsController->isNewsNotificationsEnabled();
}

void SettingsUiController::toggleNewsNotificationsEnabled(bool enable)
{
    m_settingsController->toggleNewsNotificationsEnabled(enable);
}

bool SettingsUiController::isAutoUpdateCheckEnabled()
{
    return m_settingsController->isAutoUpdateCheckEnabled();
}

void SettingsUiController::toggleAutoUpdateCheckEnabled(bool enable)
{
    m_settingsController->toggleAutoUpdateCheckEnabled(enable);
}

bool SettingsUiController::isCameraPresent()
{
#if defined Q_OS_IOS
    return true;
#elif defined Q_OS_ANDROID
    return AndroidController::instance()->isCameraPresent();
#else
    return false;
#endif
}

bool SettingsUiController::isKillSwitchEnabled()
{
    return m_settingsController->isKillSwitchEnabled();
}

void SettingsUiController::toggleKillSwitch(bool enable)
{
    m_settingsController->toggleKillSwitch(enable);
    emit killSwitchEnabledChanged();
    if (enable == false) {
        emit strictKillSwitchEnabledChanged(false);
    } else {
        emit strictKillSwitchEnabledChanged(isStrictKillSwitchEnabled());
    }
}

bool SettingsUiController::isStrictKillSwitchEnabled()
{
    return m_settingsController->isStrictKillSwitchEnabled();
}

void SettingsUiController::toggleStrictKillSwitch(bool enable)
{
    m_settingsController->toggleStrictKillSwitch(enable);
    emit strictKillSwitchEnabledChanged(enable);
}

bool SettingsUiController::isNotificationPermissionGranted()
{
#ifdef Q_OS_ANDROID
    return AndroidController::instance()->isNotificationPermissionGranted();
#else
    return true;
#endif
}

void SettingsUiController::requestNotificationPermission()
{
#ifdef Q_OS_ANDROID
    AndroidController::instance()->requestNotificationPermission();
#endif
}

QString SettingsUiController::getInstallationUuid()
{
    return m_settingsController->getInstallationUuid();
}

void SettingsUiController::enableDevMode()
{
    m_settingsController->enableDevMode();
    emit devModeEnabled();
}

bool SettingsUiController::isDevModeEnabled()
{
    return m_settingsController->isDevModeEnabled();
}

QString SettingsUiController::getDevGatewayEndpoint()
{
    return m_settingsController->devGatewayEndpoint();
}

QString SettingsUiController::getDevGatewayProxyStorages()
{
    return m_settingsController->devGatewayProxyStorages();
}

QString SettingsUiController::getDevGatewayPublicKey()
{
    return m_settingsController->devGatewayPublicKey();
}

void SettingsUiController::saveDevGatewayConfig(const QString &endpoint, const QString &proxyStorages,
                                                const QString &publicKey)
{
    m_settingsController->setDevGatewayConfig(endpoint, proxyStorages, publicKey);
    emit devGatewayConfigChanged();
}

bool SettingsUiController::isDevGatewayEnv()
{
    return m_settingsController->isDevGatewayEnv();
}

void SettingsUiController::toggleDevGatewayEnv(bool enabled)
{
    m_settingsController->toggleDevGatewayEnv(enabled);
    emit devGatewayEnvChanged(enabled);
}

bool SettingsUiController::isOnTv()
{
#ifdef Q_OS_ANDROID
    return AndroidController::instance()->isOnTv();
#else
    return false;
#endif
}

bool SettingsUiController::isHomeAdLabelVisible()
{
    return m_settingsController->isHomeAdLabelVisible();
}

void SettingsUiController::disableHomeAdLabel()
{
    m_settingsController->disableHomeAdLabel();
    emit isHomeAdLabelVisibleChanged(false);
}

bool SettingsUiController::isAwgProxyEnabled()
{
    return m_settingsController->isAwgProxyEnabled();
}

QString SettingsUiController::awgProxyHost()
{
    return m_settingsController->awgProxyHost();
}

int SettingsUiController::awgProxyPort()
{
    return static_cast<int>(m_settingsController->awgProxyPort());
}

QString SettingsUiController::awgProxyUsername()
{
    return m_settingsController->awgProxyUsername();
}

QString SettingsUiController::awgProxyPassword()
{
    return m_settingsController->awgProxyPassword();
}

QString SettingsUiController::awgProxyExcludedApp()
{
    return m_settingsController->awgProxyExcludedApp();
}

QString SettingsUiController::awgProxyBypassAddresses()
{
    return m_settingsController->awgProxyBypassAddresses();
}

void SettingsUiController::saveAwgProxySettings(bool enabled, const QString &host, int port,
                                                const QString &username, const QString &password,
                                                const QString &excludedApp, const QString &bypassAddresses)
{
    m_settingsController->setAwgProxyEnabled(enabled);
    m_settingsController->setAwgProxyHost(host.trimmed());
    m_settingsController->setAwgProxyPort(static_cast<quint16>(qBound(1, port, 65535)));
    m_settingsController->setAwgProxyUsername(username);
    m_settingsController->setAwgProxyPassword(password);
    m_settingsController->setAwgProxyExcludedApp(excludedApp.trimmed());
    m_settingsController->setAwgProxyBypassAddresses(bypassAddresses.trimmed());
    emit awgProxySettingsChanged();
}

void SettingsUiController::resetAwgProxySettings()
{
    m_settingsController->resetAwgProxySettings();
    emit awgProxySettingsChanged();
}
