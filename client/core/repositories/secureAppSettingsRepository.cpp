#include "secureAppSettingsRepository.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QUuid>

#include "core/utils/errorCodes.h"
#include "core/utils/routeModes.h"
#include "core/utils/commonStructs.h"
#include "core/utils/serverConfigUtils.h"
#include "core/utils/constants/apiKeys.h"
#include "core/utils/constants/apiConstants.h"
#include "core/utils/constants/configKeys.h"
#include "core/utils/networkUtilities.h"

using namespace amnezia;

namespace {
    constexpr char prodGatewayEndpoint[] = "http://gw.amnezia.org:80/";
}

SecureAppSettingsRepository::SecureAppSettingsRepository(SecureQSettings* settings, QObject *parent)
    : QObject(parent), m_settings(settings)
{
}

QVariant SecureAppSettingsRepository::value(const QString &key, const QVariant &defaultValue) const
{
    return m_settings->value(key, defaultValue);
}

void SecureAppSettingsRepository::setValue(const QString &key, const QVariant &value)
{
    m_settings->setValue(key, value);
}

QLocale SecureAppSettingsRepository::getAppLanguage() const
{
    QString localeStr = value("Conf/appLanguage", QLocale::system().name()).toString();
    return QLocale(localeStr);
}

void SecureAppSettingsRepository::setAppLanguage(QLocale locale)
{
    setValue("Conf/appLanguage", locale.name());
    emit appLanguageChanged(locale);
}

bool SecureAppSettingsRepository::useAmneziaDns() const
{
    return value("Conf/useAmneziaDns", true).toBool();
}

void SecureAppSettingsRepository::setUseAmneziaDns(bool enabled)
{
    setValue("Conf/useAmneziaDns", enabled);
    emit useAmneziaDnsChanged(enabled);
}

QStringList SecureAppSettingsRepository::getAllowedDnsServers() const
{
    return value("Conf/allowedDnsServers").toStringList();
}

void SecureAppSettingsRepository::setAllowedDnsServers(const QStringList &servers)
{
    setValue("Conf/allowedDnsServers", servers);
    emit allowedDnsServersChanged(servers);
}

QString SecureAppSettingsRepository::primaryDns() const
{
    constexpr char cloudFlareNs1[] = "1.1.1.1";
    return value("Conf/primaryDns", cloudFlareNs1).toString();
}

void SecureAppSettingsRepository::setPrimaryDns(const QString &dns)
{
    setValue("Conf/primaryDns", dns);
}

QString SecureAppSettingsRepository::secondaryDns() const
{
    constexpr char cloudFlareNs2[] = "1.0.0.1";
    return value("Conf/secondaryDns", cloudFlareNs2).toString();
}

void SecureAppSettingsRepository::setSecondaryDns(const QString &dns)
{
    setValue("Conf/secondaryDns", dns);
}

namespace {
    QString routeModeString(RouteMode mode) {
        switch (mode) {
        case RouteMode::VpnAllSites: return "AllSites";
        case RouteMode::VpnOnlyForwardSites: return "ForwardSites";
        case RouteMode::VpnAllExceptSites: return "ExceptSites";
        }
        return QString();
    }
}

RouteMode SecureAppSettingsRepository::routeMode() const
{
    return static_cast<RouteMode>(value("Conf/routeMode", 0).toInt());
}

void SecureAppSettingsRepository::setRouteMode(RouteMode mode)
{
    setValue("Conf/routeMode", static_cast<int>(mode));
    emit routeModeChanged(mode);
}

QVariantMap SecureAppSettingsRepository::vpnSites(RouteMode mode) const
{
    return value("Conf/" + routeModeString(mode)).toMap();
}

QStringList SecureAppSettingsRepository::siteIpList(const QVariant &value)
{
    // QVariant::toStringList() handles both a QStringList/QVariantList and a single QString
    // (a single string is returned as a one-element list), which covers the legacy format.
    QStringList result = value.toStringList();
    result.removeAll(QString());
    result.removeDuplicates();
    return result;
}

void SecureAppSettingsRepository::setVpnSites(RouteMode mode, const QVariantMap &sites)
{
    setValue("Conf/" + routeModeString(mode), sites);
}

bool SecureAppSettingsRepository::addVpnSite(RouteMode mode, const QString &site, const QStringList &ips)
{
    QVariantMap sites = vpnSites(mode);
    const bool siteExisted = sites.contains(site);

    if (siteExisted && ips.isEmpty())
        return false;

    QStringList mergedIps = siteIpList(sites.value(site));
    bool changed = !siteExisted;
    for (const QString &ip : ips) {
        if (!ip.isEmpty() && !mergedIps.contains(ip)) {
            mergedIps.append(ip);
            changed = true;
        }
    }

    if (!changed)
        return false;

    sites.insert(site, mergedIps);
    setVpnSites(mode, sites);
    emit sitesChanged(mode);
    return true;
}

void SecureAppSettingsRepository::addVpnSites(RouteMode mode, const QMap<QString, QStringList> &sites)
{
    QVariantMap allSites = vpnSites(mode);
    for (auto i = sites.constBegin(); i != sites.constEnd(); ++i) {
        const QString &site = i.key();

        QStringList mergedIps = siteIpList(allSites.value(site));
        for (const QString &ip : i.value()) {
            if (!ip.isEmpty() && !mergedIps.contains(ip))
                mergedIps.append(ip);
        }

        allSites.insert(site, mergedIps);
    }

    setVpnSites(mode, allSites);
    emit sitesChanged(mode);
}

void SecureAppSettingsRepository::removeVpnSite(RouteMode mode, const QString &site)
{
    QVariantMap sites = vpnSites(mode);
    if (!sites.contains(site))
        return;

    sites.remove(site);
    setVpnSites(mode, sites);
    emit sitesChanged(mode);
}

void SecureAppSettingsRepository::removeAllVpnSites(RouteMode mode)
{
    setVpnSites(mode, QVariantMap());
    emit sitesChanged(mode);
}

bool SecureAppSettingsRepository::isSitesSplitTunnelingEnabled() const
{
    return value("Conf/sitesSplitTunnelingEnabled", false).toBool();
}

void SecureAppSettingsRepository::setSitesSplitTunnelingEnabled(bool enabled)
{
    setValue("Conf/sitesSplitTunnelingEnabled", enabled);
    emit sitesSplitTunnelingEnabledChanged(enabled);
}

namespace {
    QString appsRouteModeString(AppsRouteMode mode) {
        switch (mode) {
        case AppsRouteMode::VpnAllApps: return "AllApps";
        case AppsRouteMode::VpnOnlyForwardApps: return "ForwardApps";
        case AppsRouteMode::VpnAllExceptApps: return "ExceptApps";
        }
        return QString();
    }
}

AppsRouteMode SecureAppSettingsRepository::appsRouteMode() const
{
    return static_cast<AppsRouteMode>(value("Conf/appsRouteMode", 0).toInt());
}

void SecureAppSettingsRepository::setAppsRouteMode(AppsRouteMode mode)
{
    setValue("Conf/appsRouteMode", static_cast<int>(mode));
    emit appsRouteModeChanged(mode);
}

QVector<InstalledAppInfo> SecureAppSettingsRepository::vpnApps(AppsRouteMode mode) const
{
    QVector<InstalledAppInfo> apps;
    auto appsArray = value("Conf/" + appsRouteModeString(mode)).toJsonArray();
    for (const auto &app : appsArray) {
        InstalledAppInfo appInfo;
        appInfo.appName = app.toObject().value("appName").toString();
        appInfo.packageName = app.toObject().value("packageName").toString();
        appInfo.appPath = app.toObject().value("appPath").toString();

        apps.push_back(appInfo);
    }
    return apps;
}

void SecureAppSettingsRepository::setVpnApps(AppsRouteMode mode, const QVector<InstalledAppInfo> &apps)
{
    QJsonArray appsArray;
    for (const auto &app : apps) {
        QJsonObject appInfo;
        appInfo.insert("appName", app.appName);
        appInfo.insert("packageName", app.packageName);
        appInfo.insert("appPath", app.appPath);
        appsArray.push_back(appInfo);
    }
    setValue("Conf/" + appsRouteModeString(mode), appsArray);
    emit appsChanged(mode);
}

bool SecureAppSettingsRepository::isAppsSplitTunnelingEnabled() const
{
    return value("Conf/appsSplitTunnelingEnabled", false).toBool();
}

void SecureAppSettingsRepository::setAppsSplitTunnelingEnabled(bool enabled)
{
    setValue("Conf/appsSplitTunnelingEnabled", enabled);
    emit appsSplitTunnelingEnabledChanged(enabled);
}

GatewayEnvironment SecureAppSettingsRepository::gatewayEnvironment(bool isTestPurchase) const
{
    if (isTestPurchase) {
        return { SANDBOX_AGW_ENDPOINT, QByteArray::fromBase64(SANDBOX_AGW_PUBLIC_KEY_B64), SANDBOX_S3_ENDPOINT, {}, true };
    }
    if (isDevGatewayEnv()) {
        return {
            devGatewayEndpoint(), QByteArray::fromBase64(devGatewayPublicKey().toUtf8()), devGatewayProxyStorages(), {}, true
        };
    }
    return { prodGatewayEndpoint, QByteArray::fromBase64(PROD_AGW_PUBLIC_KEY_B64), PROD_S3_ENDPOINT,
             FALLBACK_S3_ENDPOINT, false };
}

QString SecureAppSettingsRepository::devGatewayEndpoint() const
{
    return value("Conf/devGatewayEndpoint").toString();
}

QString SecureAppSettingsRepository::devGatewayProxyStorages() const
{
    return value("Conf/devGatewayProxyStorages").toString();
}

QString SecureAppSettingsRepository::devGatewayPublicKey() const
{
    return value("Conf/devGatewayPublicKey").toString();
}

void SecureAppSettingsRepository::setDevGatewayConfig(const QString &endpoint, const QString &proxyStorages,
                                                      const QString &publicKey)
{
    setValue("Conf/devGatewayEndpoint", endpoint);
    setValue("Conf/devGatewayProxyStorages", proxyStorages);
    setValue("Conf/devGatewayPublicKey", publicKey);
}

bool SecureAppSettingsRepository::isDevGatewayEnv() const
{
    return value("Conf/devGatewayEnv", false).toBool();
}

void SecureAppSettingsRepository::toggleDevGatewayEnv(bool enabled)
{
    setValue("Conf/devGatewayEnv", enabled);
}

QByteArray SecureAppSettingsRepository::readGatewayProxyUrls(const QString &cacheKey) const
{
    if (cacheKey.isEmpty()) {
        return {};
    }

    return value(QStringLiteral("Conf/proxyUrls/") + cacheKey).toByteArray();
}

void SecureAppSettingsRepository::writeGatewayProxyUrls(const QString &cacheKey, const QByteArray &proxyUrlsEncrypted)
{
    if (cacheKey.isEmpty()) {
        return;
    }

    setValue(QStringLiteral("Conf/proxyUrls/") + cacheKey, proxyUrlsEncrypted);
}

bool SecureAppSettingsRepository::isKillSwitchEnabled() const
{
    return value("Conf/killSwitchEnabled", true).toBool();
}

void SecureAppSettingsRepository::setKillSwitchEnabled(bool enabled)
{
    setValue("Conf/killSwitchEnabled", enabled);
}

bool SecureAppSettingsRepository::isStrictKillSwitchEnabled() const
{
    return value("Conf/strictKillSwitchEnabled", false).toBool();
}

void SecureAppSettingsRepository::setStrictKillSwitchEnabled(bool enabled)
{
    setValue("Conf/strictKillSwitchEnabled", enabled);
}

bool SecureAppSettingsRepository::isAutoConnect() const
{
    return value("Conf/autoConnect", false).toBool();
}

void SecureAppSettingsRepository::setAutoConnect(bool enabled)
{
    setValue("Conf/autoConnect", enabled);
}

bool SecureAppSettingsRepository::isStartMinimized() const
{
    return value("Conf/startMinimized", false).toBool();
}

void SecureAppSettingsRepository::setStartMinimized(bool enabled)
{
    setValue("Conf/startMinimized", enabled);
}

bool SecureAppSettingsRepository::isScreenshotsEnabled() const
{
    return value("Conf/screenshotsEnabled", true).toBool();
}

void SecureAppSettingsRepository::setScreenshotsEnabled(bool enabled)
{
    setValue("Conf/screenshotsEnabled", enabled);
    emit screenshotsEnabledChanged(enabled);
}

int SecureAppSettingsRepository::countryListSortMode(const QString &listId) const
{
    return value("Conf/countryListSortMode/" + listId, 0).toInt();
}

void SecureAppSettingsRepository::setCountryListSortMode(const QString &listId, int mode)
{
    setValue("Conf/countryListSortMode/" + listId, mode);
}

QStringList SecureAppSettingsRepository::favoriteLocations(const QString &serverId) const
{
    QStringList codes = value("Conf/favoriteLocations").toMap().value(serverId).toStringList();
    codes.removeAll(QString());
    codes.removeDuplicates();
    codes.sort();
    return codes;
}

void SecureAppSettingsRepository::setFavoriteLocations(const QString &serverId, const QStringList &codes)
{
    if (serverId.isEmpty()) {
        return;
    }
    QVariantMap favorites = value("Conf/favoriteLocations").toMap();
    if (codes.isEmpty()) {
        favorites.remove(serverId);
    } else {
        favorites.insert(serverId, codes);
    }
    setValue("Conf/favoriteLocations", favorites);
}

void SecureAppSettingsRepository::removeFavoriteLocations(const QString &serverId)
{
    QVariantMap favorites = value("Conf/favoriteLocations").toMap();
    if (favorites.remove(serverId) > 0) {
        setValue("Conf/favoriteLocations", favorites);
    }
}

void SecureAppSettingsRepository::migrateLegacyFavoriteLocations(const QStringList &serverIds)
{
    // Before per-subscription favorites the key held one list shared by all servers
    const QVariant stored = value("Conf/favoriteLocations");
    const int type = stored.typeId();
    if (type != QMetaType::QStringList && type != QMetaType::QVariantList && type != QMetaType::QString) {
        return;
    }

    QStringList codes = stored.toStringList();
    codes.removeAll(QString());
    codes.removeDuplicates();

    QVariantMap favorites;
    if (!codes.isEmpty()) {
        for (const QString &serverId : serverIds) {
            favorites.insert(serverId, codes);
        }
    }
    setValue("Conf/favoriteLocations", favorites);
}

bool SecureAppSettingsRepository::isNewsNotifications() const
{
    return value("Conf/newsNotifications", true).toBool();
}

void SecureAppSettingsRepository::setNewsNotifications(bool enabled)
{
    setValue("Conf/newsNotifications", enabled);
}

bool SecureAppSettingsRepository::isAutoUpdateCheckEnabled() const
{
    return value("Conf/autoUpdateCheck", true).toBool();
}

void SecureAppSettingsRepository::setAutoUpdateCheckEnabled(bool enabled)
{
    setValue("Conf/autoUpdateCheck", enabled);
}

bool SecureAppSettingsRepository::isSaveLogs() const
{
    return value("Conf/saveLogs", false).toBool();
}

void SecureAppSettingsRepository::setSaveLogs(bool enabled)
{
    setValue("Conf/saveLogs", enabled);
    emit saveLogsChanged(enabled);
}

QDateTime SecureAppSettingsRepository::getLogEnableDate() const
{
    return value("Conf/logEnableDate").toDateTime();
}

void SecureAppSettingsRepository::setLogEnableDate(const QDateTime &date)
{
    setValue("Conf/logEnableDate", date);
}

QString SecureAppSettingsRepository::getInstallationUuid(bool createIfNotExists) const
{
    auto uuid = value("Conf/installationUuid", "").toString();
    if (createIfNotExists && uuid.isEmpty()) {
        uuid = QUuid::createUuid().toString();
        uuid.remove(0, 1);
        uuid.chop(1);
        const_cast<SecureAppSettingsRepository*>(this)->setValue("Conf/installationUuid", uuid);
    } else if (uuid.contains("{") && uuid.contains("}")) {
        uuid.remove(0, 1);
        uuid.chop(1);
        const_cast<SecureAppSettingsRepository*>(this)->setValue("Conf/installationUuid", uuid);
    }
    return uuid;
}

QStringList SecureAppSettingsRepository::getReadNewsIds() const
{
    return value("News/readIds").toStringList();
}

void SecureAppSettingsRepository::setReadNewsIds(const QStringList &ids)
{
    setValue("News/readIds", ids);
}

bool SecureAppSettingsRepository::isHomeAdLabelVisible() const
{
    return value("Conf/homeAdLabelVisible", true).toBool();
}

void SecureAppSettingsRepository::disableHomeAdLabel()
{
    setValue("Conf/homeAdLabelVisible", false);
}

QByteArray SecureAppSettingsRepository::backupAppConfig() const
{
    return m_settings->backupAppConfig();
}

bool SecureAppSettingsRepository::restoreAppConfig(const QByteArray &cfg)
{
    return m_settings->restoreAppConfig(cfg);
}

void SecureAppSettingsRepository::clearSettings()
{
    auto uuid = getInstallationUuid(false);
    m_settings->clearSettings();
    m_settings->setValue("Conf/installationUuid", uuid);
    emit settingsCleared();
}

void SecureAppSettingsRepository::setInstallationUuid(const QString &uuid)
{
    m_settings->setValue("Conf/installationUuid", uuid);
}

QByteArray SecureAppSettingsRepository::xraySavedConfigs() const
{
    return value("Xray/savedConfigs").toByteArray();
}

void SecureAppSettingsRepository::setXraySavedConfigs(const QByteArray &data)
{
    setValue("Xray/savedConfigs", data);
}

QString SecureAppSettingsRepository::localProxyOwnerId() const
{
    return value("Conf/localProxyOwnerId", "").toString();
}

void SecureAppSettingsRepository::setLocalProxyOwnerId(const QString &serverId)
{
    setValue("Conf/localProxyOwnerId", serverId);
}

quint16 SecureAppSettingsRepository::localProxyPort() const
{
    return static_cast<quint16>(value("Conf/localProxyPort", 10808).toUInt());
}

void SecureAppSettingsRepository::setLocalProxyPort(quint16 port)
{
    setValue("Conf/localProxyPort", port);
}

bool SecureAppSettingsRepository::isLocalProxyPortUserDefined() const
{
    return value("Conf/localProxyPortUserDefined", false).toBool();
}

void SecureAppSettingsRepository::setLocalProxyPortUserDefined(bool userDefined)
{
    setValue("Conf/localProxyPortUserDefined", userDefined);
}

bool SecureAppSettingsRepository::isAwgProxyEnabled() const
{
    return value("Conf/awgProxyEnabled", false).toBool();
}

void SecureAppSettingsRepository::setAwgProxyEnabled(bool enabled)
{
    setValue("Conf/awgProxyEnabled", enabled);
    emit awgProxySettingsChanged();
}

QString SecureAppSettingsRepository::awgProxyHost() const
{
    return value("Conf/awgProxyHost", QStringLiteral("127.0.0.1")).toString();
}

void SecureAppSettingsRepository::setAwgProxyHost(const QString &host)
{
    setValue("Conf/awgProxyHost", host);
    emit awgProxySettingsChanged();
}

quint16 SecureAppSettingsRepository::awgProxyPort() const
{
    return static_cast<quint16>(value("Conf/awgProxyPort", 10808).toUInt());
}

void SecureAppSettingsRepository::setAwgProxyPort(quint16 port)
{
    setValue("Conf/awgProxyPort", port);
    emit awgProxySettingsChanged();
}

QString SecureAppSettingsRepository::awgProxyUsername() const
{
    return value("Conf/awgProxyUsername", QString()).toString();
}

void SecureAppSettingsRepository::setAwgProxyUsername(const QString &username)
{
    setValue("Conf/awgProxyUsername", username);
    emit awgProxySettingsChanged();
}

QString SecureAppSettingsRepository::awgProxyPassword() const
{
    return value("Conf/awgProxyPassword", QString()).toString();
}

void SecureAppSettingsRepository::setAwgProxyPassword(const QString &password)
{
    setValue("Conf/awgProxyPassword", password);
    emit awgProxySettingsChanged();
}

QString SecureAppSettingsRepository::awgProxyExcludedApp() const
{
    return value("Conf/awgProxyExcludedApp", QString()).toString();
}

void SecureAppSettingsRepository::setAwgProxyExcludedApp(const QString &app)
{
    setValue("Conf/awgProxyExcludedApp", app);
    emit awgProxySettingsChanged();
}

QString SecureAppSettingsRepository::awgProxyBypassAddresses() const
{
    return value("Conf/awgProxyBypassAddresses", QString()).toString();
}

void SecureAppSettingsRepository::setAwgProxyBypassAddresses(const QString &addresses)
{
    setValue("Conf/awgProxyBypassAddresses", addresses);
    emit awgProxySettingsChanged();
}
