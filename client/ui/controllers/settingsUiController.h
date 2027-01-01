#ifndef SETTINGSUICONTROLLER_H
#define SETTINGSUICONTROLLER_H

#include <QObject>

#include "core/controllers/settingsController.h"
#include "core/controllers/serversController.h"
#include "core/utils/errorCodes.h"
#include "core/utils/routeModes.h"
#include "core/utils/commonStructs.h"

class SettingsUiController : public QObject
{
    Q_OBJECT
public:
    explicit SettingsUiController(SettingsController* settingsController,
                                 ServersController* serversController,
                                 QObject *parent = nullptr);

    Q_PROPERTY(QString primaryDns READ getPrimaryDns WRITE setPrimaryDns NOTIFY primaryDnsChanged)
    Q_PROPERTY(QString secondaryDns READ getSecondaryDns WRITE setSecondaryDns NOTIFY secondaryDnsChanged)
    Q_PROPERTY(bool isLoggingEnabled READ isLoggingEnabled WRITE toggleLogging NOTIFY loggingStateChanged)
    Q_PROPERTY(bool isNotificationPermissionGranted READ isNotificationPermissionGranted NOTIFY onNotificationStateChanged)
    Q_PROPERTY(bool isKillSwitchEnabled READ isKillSwitchEnabled WRITE toggleKillSwitch NOTIFY killSwitchEnabledChanged)
    Q_PROPERTY(bool strictKillSwitchEnabled READ isStrictKillSwitchEnabled WRITE toggleStrictKillSwitch NOTIFY strictKillSwitchEnabledChanged)

    Q_PROPERTY(bool isDevModeEnabled READ isDevModeEnabled NOTIFY devModeEnabled)
    Q_PROPERTY(QString devGatewayEndpoint READ getDevGatewayEndpoint NOTIFY devGatewayConfigChanged)
    Q_PROPERTY(QString devGatewayProxyStorages READ getDevGatewayProxyStorages NOTIFY devGatewayConfigChanged)
    Q_PROPERTY(QString devGatewayPublicKey READ getDevGatewayPublicKey NOTIFY devGatewayConfigChanged)
    Q_PROPERTY(bool isDevGatewayEnv READ isDevGatewayEnv WRITE toggleDevGatewayEnv NOTIFY devGatewayEnvChanged)

    Q_PROPERTY(bool isHomeAdLabelVisible READ isHomeAdLabelVisible NOTIFY isHomeAdLabelVisibleChanged)
    Q_PROPERTY(bool autoStartEnabled READ isAutoStartEnabled NOTIFY autoStartChanged)
    Q_PROPERTY(bool startMinimized READ isStartMinimizedEnabled NOTIFY startMinimizedChanged)
    Q_PROPERTY(bool awgProxyEnabled READ isAwgProxyEnabled NOTIFY awgProxySettingsChanged)
    Q_PROPERTY(QString awgProxyHost READ awgProxyHost NOTIFY awgProxySettingsChanged)
    Q_PROPERTY(int awgProxyPort READ awgProxyPort NOTIFY awgProxySettingsChanged)
    Q_PROPERTY(QString awgProxyUsername READ awgProxyUsername NOTIFY awgProxySettingsChanged)
    Q_PROPERTY(QString awgProxyPassword READ awgProxyPassword NOTIFY awgProxySettingsChanged)
    Q_PROPERTY(QString awgProxyExcludedApp READ awgProxyExcludedApp NOTIFY awgProxySettingsChanged)
    Q_PROPERTY(QString awgProxyBypassAddresses READ awgProxyBypassAddresses NOTIFY awgProxySettingsChanged)

public slots:
    void toggleAmneziaDns(bool enable);
    bool isAmneziaDnsEnabled();

    QString getPrimaryDns();
    void setPrimaryDns(const QString &dns);

    QString getSecondaryDns();
    void setSecondaryDns(const QString &dns);

    bool isLoggingEnabled();
    void toggleLogging(bool enable);

    void exportLogsFile(const QString &fileName);
    void clearLogs();

    void backupAppConfig(const QString &fileName);
    void restoreAppConfig(const QString &fileName);
    void restoreAppConfigFromData(const QByteArray &data);

    QString getAppVersion();

    void clearSettings();

    bool isAutoConnectEnabled();
    void toggleAutoConnect(bool enable);

    bool isAutoStartEnabled();
    void toggleAutoStart(bool enable);

    bool isStartMinimizedEnabled();
    void toggleStartMinimized(bool enable);

    bool isNewsNotificationsEnabled();
    void toggleNewsNotificationsEnabled(bool enable);

    bool isAutoUpdateCheckEnabled();
    void toggleAutoUpdateCheckEnabled(bool enable);

    bool isScreenshotsEnabled();
    void toggleScreenshotsEnabled(bool enable);

    bool isCameraPresent();

    bool isKillSwitchEnabled();
    void toggleKillSwitch(bool enable);

    bool isStrictKillSwitchEnabled();
    void toggleStrictKillSwitch(bool enable);

    bool isNotificationPermissionGranted();
    void requestNotificationPermission();

    QString getInstallationUuid();

    void enableDevMode();
    bool isDevModeEnabled();

    QString getDevGatewayEndpoint();
    QString getDevGatewayProxyStorages();
    QString getDevGatewayPublicKey();
    void saveDevGatewayConfig(const QString &endpoint, const QString &proxyStorages, const QString &publicKey);
    bool isDevGatewayEnv();
    void toggleDevGatewayEnv(bool enabled);

    bool isOnTv();

    bool isHomeAdLabelVisible();
    void disableHomeAdLabel();

    bool isAwgProxyEnabled();
    QString awgProxyHost();
    int awgProxyPort();
    QString awgProxyUsername();
    QString awgProxyPassword();
    QString awgProxyExcludedApp();
    QString awgProxyBypassAddresses();
    void saveAwgProxySettings(bool enabled, const QString &host, int port,
                              const QString &username, const QString &password,
                              const QString &excludedApp, const QString &bypassAddresses);
    void resetAwgProxySettings();

signals:
    void primaryDnsChanged();
    void secondaryDnsChanged();
    void loggingStateChanged();
    void killSwitchEnabledChanged();
    void strictKillSwitchEnabledChanged(bool enabled);

    void restoreBackupFinished();
    void changeSettingsFinished(const QString &finishedMessage);
    void errorOccurred(ErrorCode errorCode);

    void saveFile(const QString &fileName, const QString &data);

    void importBackupFromOutside(QString filePath);

    void amneziaDnsToggled(bool enable);

    void loggingDisableByWatcher();

    void appLanguageChanged();
    void resetLanguageToSystem();

    void onNotificationStateChanged();

    void devModeEnabled();
    void devGatewayConfigChanged();
    void devGatewayEnvChanged(bool enabled);

    void activityPaused();
    void activityResumed();

    void isHomeAdLabelVisibleChanged(bool visible);
    void autoStartChanged();
    void startMinimizedChanged();
    void awgProxySettingsChanged();

private:
    SettingsController* m_settingsController;
    ServersController* m_serversController;
};

#endif
