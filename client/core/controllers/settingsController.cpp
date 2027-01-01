#include "settingsController.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QOperatingSystemVersion>

#include "version.h"
#include "ui/utils/qAutoStart.h"
#include "logger.h"
#include "core/controllers/logsController.h"
#if defined(Q_OS_IOS) || defined(MACOS_NE)
    #include "core/utils/swiftBridge.h"
#endif

QString getPlatformName()
{
#if defined(Q_OS_WINDOWS)
    return "Windows";
#elif defined(Q_OS_ANDROID)
    return "Android";
#elif defined(Q_OS_LINUX)
    return "Linux";
#elif defined(Q_OS_MACX)
    return "MacOS";
#elif defined(Q_OS_IOS)
    return "iOS";
#else
    return "Unknown";
#endif
}

SettingsController::SettingsController(SecureServersRepository* serversRepository,
                                     SecureAppSettingsRepository* appSettingsRepository,
                                     QObject* parent)
    : QObject(parent),
      m_serversRepository(serversRepository),
      m_appSettingsRepository(appSettingsRepository)
{
    m_appVersion = QString("%1 (%2, %3)").arg(QString(APP_VERSION), __DATE__, GIT_COMMIT_HASH);
    m_isDevModeEnabled = m_appSettingsRepository->isDevGatewayEnv();
}

void SettingsController::toggleAmneziaDns(bool enable)
{
    m_appSettingsRepository->setUseAmneziaDns(enable);
}

bool SettingsController::isAmneziaDnsEnabled() const
{
    return m_appSettingsRepository->useAmneziaDns();
}

QString SettingsController::getPrimaryDns() const
{
    return m_appSettingsRepository->primaryDns();
}

void SettingsController::setPrimaryDns(const QString &dns)
{
    m_appSettingsRepository->setPrimaryDns(dns);
}

QString SettingsController::getSecondaryDns() const
{
    return m_appSettingsRepository->secondaryDns();
}

void SettingsController::setSecondaryDns(const QString &dns)
{
    m_appSettingsRepository->setSecondaryDns(dns);
}

bool SettingsController::isLoggingEnabled() const
{
    return m_appSettingsRepository->isSaveLogs();
}

void SettingsController::toggleLogging(bool enable)
{
    m_appSettingsRepository->setSaveLogs(enable);
#ifndef Q_OS_ANDROID
    if (!enable) {
        Logger::deInit();
    } else {
        if (!Logger::init(false)) {
            qWarning() << "Initialization of debug subsystem failed";
        }
    }
#endif
#if defined(Q_OS_IOS) || defined(MACOS_NE)
    SWIFT_BRIDGE_NAMESPACE::toggleLogging(enable);
#endif
    Logger::setServiceLogsEnabled(enable);

    if (enable) {
        m_appSettingsRepository->setLogEnableDate(QDateTime::currentDateTime());
    }
}

void SettingsController::clearLogs()
{
    LogsController::clear(LogsController::Stream::App);
    LogsController::clear(LogsController::Stream::Tunnel);
}

QByteArray SettingsController::backupAppConfig() const
{
    QByteArray data = m_appSettingsRepository->backupAppConfig();
    QJsonDocument doc = QJsonDocument::fromJson(data);
    QJsonObject config = doc.object();

    config["AppPlatform"] = getPlatform();
    config["Conf/autoStart"] = isAutoStartEnabled();
    config["Conf/killSwitchEnabled"] = isKillSwitchEnabled();
    config["Conf/strictKillSwitchEnabled"] = isStrictKillSwitchEnabled();
    config["Conf/useAmneziaDns"] = isAmneziaDnsEnabled();

    return QJsonDocument(config).toJson();
}

int SettingsController::unsupportedFormatConfigsSkippedCount() const
{
    return m_serversRepository->unsupportedFormatConfigsCount();
}

ErrorCode SettingsController::restoreAppConfigFromData(const QByteArray &data)
{
    if (!m_appSettingsRepository->restoreAppConfig(data)) {
        return ErrorCode::RestoreBackupInvalidError;
    }

    m_serversRepository->invalidateCache();

    QJsonObject newConfigData = QJsonDocument::fromJson(data).object();

#if defined(Q_OS_WINDOWS) || defined(Q_OS_LINUX) || defined(Q_OS_MACX)
    bool autoStart = false;
    if (newConfigData.contains("Conf/autoStart")) {
        autoStart = newConfigData["Conf/autoStart"].toBool();
    }
    toggleAutoStart(autoStart);
#endif

#if defined(Q_OS_WINDOWS) || defined(Q_OS_ANDROID)
    int appSplitTunnelingRouteMode = newConfigData.value("Conf/appsRouteMode").toInt();
    bool appSplittunnelingEnabled =
            newConfigData.value("Conf/appsSplitTunnelingEnabled").toVariant().toString().toLower() == "true";
    emit appSplitTunnelingRouteModeChanged(static_cast<AppsRouteMode>(appSplitTunnelingRouteMode));

    #if defined(Q_OS_WINDOWS)
        emit appSplitTunnelingRouteModeChanged(AppsRouteMode::VpnAllExceptApps);
    #endif

    if (newConfigData.contains("AppPlatform")) {
            if (newConfigData.value("AppPlatform").toString() != getPlatform()) {
                emit appSplitTunnelingClearAppsList();
            }
    }
    
    emit appSplitTunnelingToggled(appSplittunnelingEnabled);
#endif

    int siteSplitTunnelingRouteMode = newConfigData.value("Conf/routeMode").toInt();
    bool siteSplittunnelingEnabled =
            newConfigData.value("Conf/sitesSplitTunnelingEnabled").toVariant().toString().toLower() == "true";
    emit siteSplitTunnelingRouteModeChanged(static_cast<RouteMode>(siteSplitTunnelingRouteMode));
    emit siteSplitTunnelingToggled(siteSplittunnelingEnabled);

#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    m_appSettingsRepository->setAutoConnect(false);
    m_appSettingsRepository->setStartMinimized(false);
    m_appSettingsRepository->setKillSwitchEnabled(false);
    m_appSettingsRepository->setStrictKillSwitchEnabled(false);
#endif

    return ErrorCode::NoError;
}

QString SettingsController::getAppVersion() const
{
    return m_appVersion;
}

void SettingsController::clearSettings()
{
    m_appSettingsRepository->clearSettings();

    m_serversRepository->clearServers();

    emit siteSplitTunnelingRouteModeChanged(RouteMode::VpnOnlyForwardSites);
    emit siteSplitTunnelingToggled(false);

    emit appSplitTunnelingRouteModeChanged(AppsRouteMode::VpnAllExceptApps);
    emit appSplitTunnelingToggled(false);

    toggleAutoStart(false);
}

bool SettingsController::isAutoConnectEnabled() const
{
    return m_appSettingsRepository->isAutoConnect();
}

void SettingsController::toggleAutoConnect(bool enable)
{
    m_appSettingsRepository->setAutoConnect(enable);
}

bool SettingsController::isAutoStartEnabled() const
{
    return Autostart::isAutostart();
}

void SettingsController::toggleAutoStart(bool enable)
{
    Autostart::setAutostart(enable);
    if (!enable) {
        toggleStartMinimized(false);
    }
}

bool SettingsController::isStartMinimizedEnabled() const
{
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    if (!isAutoStartEnabled()) {
        return false;
    }
#endif
    return m_appSettingsRepository->isStartMinimized();
}

void SettingsController::toggleStartMinimized(bool enable)
{
    m_appSettingsRepository->setStartMinimized(enable);
}

bool SettingsController::isScreenshotsEnabled() const
{
    return m_appSettingsRepository->isScreenshotsEnabled();
}

void SettingsController::toggleScreenshotsEnabled(bool enable)
{
    m_appSettingsRepository->setScreenshotsEnabled(enable);
}

bool SettingsController::isNewsNotificationsEnabled() const
{
    return m_appSettingsRepository->isNewsNotifications();
}

void SettingsController::toggleNewsNotificationsEnabled(bool enable)
{
    m_appSettingsRepository->setNewsNotifications(enable);
}

bool SettingsController::isAutoUpdateCheckEnabled() const
{
    return m_appSettingsRepository->isAutoUpdateCheckEnabled();
}

void SettingsController::toggleAutoUpdateCheckEnabled(bool enable)
{
    m_appSettingsRepository->setAutoUpdateCheckEnabled(enable);
}

bool SettingsController::isKillSwitchEnabled() const
{
    return m_appSettingsRepository->isKillSwitchEnabled();
}

void SettingsController::toggleKillSwitch(bool enable)
{
    m_appSettingsRepository->setKillSwitchEnabled(enable);
}

bool SettingsController::isStrictKillSwitchEnabled() const
{
    return m_appSettingsRepository->isStrictKillSwitchEnabled();
}

void SettingsController::toggleStrictKillSwitch(bool enable)
{
    m_appSettingsRepository->setStrictKillSwitchEnabled(enable);
}

QString SettingsController::getInstallationUuid(bool createIfNotExists) const
{
    return m_appSettingsRepository->getInstallationUuid(createIfNotExists);
}

void SettingsController::enableDevMode()
{
    m_isDevModeEnabled = true;
}

bool SettingsController::isDevModeEnabled() const
{
    return m_isDevModeEnabled;
}

QString SettingsController::devGatewayEndpoint() const
{
    return m_appSettingsRepository->devGatewayEndpoint();
}

QString SettingsController::devGatewayProxyStorages() const
{
    return m_appSettingsRepository->devGatewayProxyStorages();
}

QString SettingsController::devGatewayPublicKey() const
{
    return m_appSettingsRepository->devGatewayPublicKey();
}

void SettingsController::setDevGatewayConfig(const QString &endpoint, const QString &proxyStorages,
                                             const QString &publicKey)
{
    m_appSettingsRepository->setDevGatewayConfig(endpoint, proxyStorages, publicKey);
}

bool SettingsController::isDevGatewayEnv() const
{
    return m_appSettingsRepository->isDevGatewayEnv();
}

void SettingsController::toggleDevGatewayEnv(bool enabled)
{
    m_appSettingsRepository->toggleDevGatewayEnv(enabled);
}

bool SettingsController::isHomeAdLabelVisible() const
{
    return m_appSettingsRepository->isHomeAdLabelVisible();
}

void SettingsController::disableHomeAdLabel()
{
    m_appSettingsRepository->disableHomeAdLabel();
}

void SettingsController::checkIfNeedDisableLogs()
{
    if (m_appSettingsRepository->isSaveLogs()) {
        m_loggingDisableDate = m_appSettingsRepository->getLogEnableDate().addDays(14);
        if (m_loggingDisableDate <= QDateTime::currentDateTime()) {
            toggleLogging(false);
            clearLogs();
        }
    }
}

QString SettingsController::getPlatform() const
{
    return getPlatformName();
}

QLocale SettingsController::getAppLanguage() const
{
    return m_appSettingsRepository->getAppLanguage();
}

void SettingsController::setAppLanguage(const QLocale &locale)
{
    m_appSettingsRepository->setAppLanguage(locale);
}

QString SettingsController::nextAvailableServerName() const
{
    return m_serversRepository->nextAvailableServerName();
}

bool SettingsController::isAwgProxyEnabled() const
{
    return m_appSettingsRepository->isAwgProxyEnabled();
}

void SettingsController::setAwgProxyEnabled(bool enabled)
{
    m_appSettingsRepository->setAwgProxyEnabled(enabled);
}

QString SettingsController::awgProxyHost() const
{
    return m_appSettingsRepository->awgProxyHost();
}

void SettingsController::setAwgProxyHost(const QString &host)
{
    m_appSettingsRepository->setAwgProxyHost(host);
}

quint16 SettingsController::awgProxyPort() const
{
    return m_appSettingsRepository->awgProxyPort();
}

void SettingsController::setAwgProxyPort(quint16 port)
{
    m_appSettingsRepository->setAwgProxyPort(port);
}

QString SettingsController::awgProxyUsername() const
{
    return m_appSettingsRepository->awgProxyUsername();
}

void SettingsController::setAwgProxyUsername(const QString &username)
{
    m_appSettingsRepository->setAwgProxyUsername(username);
}

QString SettingsController::awgProxyPassword() const
{
    return m_appSettingsRepository->awgProxyPassword();
}

void SettingsController::setAwgProxyPassword(const QString &password)
{
    m_appSettingsRepository->setAwgProxyPassword(password);
}

QString SettingsController::awgProxyExcludedApp() const
{
    return m_appSettingsRepository->awgProxyExcludedApp();
}

void SettingsController::setAwgProxyExcludedApp(const QString &app)
{
    m_appSettingsRepository->setAwgProxyExcludedApp(app);
}

QString SettingsController::awgProxyBypassAddresses() const
{
    return m_appSettingsRepository->awgProxyBypassAddresses();
}

void SettingsController::setAwgProxyBypassAddresses(const QString &addresses)
{
    m_appSettingsRepository->setAwgProxyBypassAddresses(addresses);
}

void SettingsController::resetAwgProxySettings()
{
    m_appSettingsRepository->setAwgProxyEnabled(false);
    m_appSettingsRepository->setAwgProxyHost(QStringLiteral("127.0.0.1"));
    m_appSettingsRepository->setAwgProxyPort(10808);
    m_appSettingsRepository->setAwgProxyUsername(QString());
    m_appSettingsRepository->setAwgProxyPassword(QString());
    m_appSettingsRepository->setAwgProxyExcludedApp(QString());
    m_appSettingsRepository->setAwgProxyBypassAddresses(QString());
}
