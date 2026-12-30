#include "core/utils/networkUtilities.h"
#include "ipSplitTunnelingController.h"
#include <QDebug>
#include <QJsonObject>
#include <QUrl>
#include <algorithm>

namespace
{
    QString siteKey(QString hostname)
    {
        if (hostname.endsWith('.'))
            hostname.chop(1);
        return hostname.toLower();
    }

    bool siteLessThan(const QPair<QString, QStringList> &a, const QPair<QString, QStringList> &b)
    {
        const bool aIp = NetworkUtilities::checkIpSubnetFormat(a.first);
        const bool bIp = NetworkUtilities::checkIpSubnetFormat(b.first);
        if (aIp != bIp)
            return aIp;

        const bool aWildcard = a.first.startsWith("*.");
        const bool bWildcard = b.first.startsWith("*.");
        const auto aName = QStringView(a.first).sliced(aWildcard ? 2 : 0);
        const auto bName = QStringView(b.first).sliced(bWildcard ? 2 : 0);
        const int order = aName.compare(bName, Qt::CaseInsensitive);
        return order == 0 ? !aWildcard && bWildcard : order < 0;
    }
}

IpSplitTunnelingController::IpSplitTunnelingController(SecureAppSettingsRepository* appSettingsRepository, QObject* parent)
    : QObject(parent),
      m_appSettingsRepository(appSettingsRepository)
{
    m_currentRouteMode = m_appSettingsRepository->routeMode();
    if (m_currentRouteMode == RouteMode::VpnAllSites) { // for old split tunneling configs
        m_appSettingsRepository->setRouteMode(RouteMode::VpnOnlyForwardSites);
        m_currentRouteMode = RouteMode::VpnOnlyForwardSites;
    }
    fillSites();
}

bool IpSplitTunnelingController::addSiteInternal(const QString &hostname)
{
    for (const auto &site : std::as_const(m_sites)) {
        if (siteKey(site.first) == hostname)
            return false;
    }
    const auto site = qMakePair(hostname, QStringList());
    m_sites.insert(std::lower_bound(m_sites.begin(), m_sites.end(), site, siteLessThan), site);
    m_appSettingsRepository->addVpnSite(m_currentRouteMode, hostname);
    return true;
}

void IpSplitTunnelingController::addSites(const QMap<QString, QStringList> &sites, bool replaceExisting)
{
    QMap<QString, QStringList> merged;
    if (!replaceExisting) {
        const auto existing = m_appSettingsRepository->vpnSites(m_currentRouteMode);
        for (auto it = existing.cbegin(); it != existing.cend(); ++it)
            merged[siteKey(it.key())].append(SecureAppSettingsRepository::siteIpList(it.value()));
    }
    for (auto it = sites.cbegin(); it != sites.cend(); ++it)
        merged[siteKey(it.key())].append(it.value());

    m_sites.clear();
    for (auto it = merged.begin(); it != merged.end(); ++it) {
        auto &ips = it.value();
        if (it.key().startsWith("*."))
            ips.clear();
        ips.removeAll(QString());
        ips.removeDuplicates();
        m_sites.append(qMakePair(it.key(), ips));
    }
    std::sort(m_sites.begin(), m_sites.end(), siteLessThan);
    m_appSettingsRepository->replaceVpnSites(m_currentRouteMode, merged);
}

bool IpSplitTunnelingController::addSite(const QString &hostname)
{
    const QString normalized = normalizeHostname(hostname);
    if (!validateHostname(normalized) || !addSiteInternal(normalized))
        return false;

    if (!NetworkUtilities::checkIpSubnetFormat(normalized) && !normalized.startsWith("*."))
        resolveSite(normalized);
    return true;
}

bool IpSplitTunnelingController::removeSite(const QString &hostname)
{
    for (int i = 0; i < m_sites.size(); i++) {
        if (m_sites[i].first == hostname) {
            m_sites.removeAt(i);
            m_appSettingsRepository->removeVpnSite(m_currentRouteMode, hostname);
            return true;
        }
    }
    return false;
}

void IpSplitTunnelingController::removeSites()
{
    m_sites.clear();
    m_appSettingsRepository->removeAllVpnSites(m_currentRouteMode);
}

void IpSplitTunnelingController::setRouteMode(RouteMode routeMode)
{
    m_currentRouteMode = routeMode;
    fillSites();
    m_appSettingsRepository->setRouteMode(routeMode);
}

void IpSplitTunnelingController::toggleSplitTunneling(bool enabled)
{
    m_appSettingsRepository->setSitesSplitTunnelingEnabled(enabled);
}

RouteMode IpSplitTunnelingController::getRouteMode() const
{
    return m_currentRouteMode;
}

bool IpSplitTunnelingController::isSplitTunnelingEnabled() const
{
    return m_appSettingsRepository->isSitesSplitTunnelingEnabled();
}

QVector<QPair<QString, QStringList>> IpSplitTunnelingController::getCurrentSites() const
{
    return m_sites;
}

void IpSplitTunnelingController::fillSites()
{
    QVariantMap sitesMap = m_appSettingsRepository->vpnSites(m_currentRouteMode);
    m_sites.clear();
    for (auto it = sitesMap.begin(); it != sitesMap.end(); ++it) {
        m_sites.append(qMakePair(it.key(), SecureAppSettingsRepository::siteIpList(it.value())));
    }
    std::sort(m_sites.begin(), m_sites.end(), siteLessThan);
}

QString IpSplitTunnelingController::normalizeHostname(const QString &hostname) const
{
    QString normalized = hostname.trimmed();
    normalized.replace("https://", "");
    normalized.replace("http://", "");
    normalized.replace("ftp://", "");

    if (NetworkUtilities::ipAddressWithSubnetRegExp().exactMatch(normalized)) {
        return normalized;
    }

    const QStringList parts = normalized.split("/", Qt::SkipEmptyParts);
    return parts.isEmpty() ? QString() : siteKey(parts.first());
}

bool IpSplitTunnelingController::validateHostname(const QString &hostname) const
{
    if (hostname.isEmpty()) {
        return false;
    }
    if (!hostname.contains(".") && !NetworkUtilities::ipAddressWithSubnetRegExp().exactMatch(hostname)) {
        return false;
    }
    return true;
}

void IpSplitTunnelingController::resolveSite(const QString &hostname)
{
    QHostInfo::lookupHost(hostname, this, [this, hostname, mode = m_currentRouteMode](const QHostInfo &hostInfo) {
        if (mode != m_currentRouteMode)
            return;

        QStringList ips;
        for (const auto &addr : hostInfo.addresses()) {
            if (addr.protocol() == QAbstractSocket::IPv4Protocol)
                ips.append(addr.toString());
        }
        ips.removeDuplicates();
        if (!ips.isEmpty())
            processSiteAfterResolve(hostname, ips);
    });
}

void IpSplitTunnelingController::processSiteAfterResolve(const QString &hostname, const QStringList &ips)
{
    for (int i = 0; i < m_sites.size(); i++) {
        if (m_sites[i].first == hostname) {
            for (const QString &ip : ips) {
                if (!ip.isEmpty() && !m_sites[i].second.contains(ip)) {
                    m_sites[i].second.append(ip);
                }
            }
            m_appSettingsRepository->addVpnSite(m_currentRouteMode, hostname, ips);
            return;
        }
    }
}

bool IpSplitTunnelingController::importSitesFromJson(const QByteArray& jsonData, bool replaceExisting, QString &errorMessage)
{
    errorMessage.clear();
    QJsonParseError parseError;
    QJsonDocument jsonDocument = QJsonDocument::fromJson(jsonData, &parseError);
    
    if (parseError.error != QJsonParseError::NoError) {
        errorMessage = tr("Failed to parse JSON data: %1").arg(parseError.errorString());
        return false;
    }
    
    if (!jsonDocument.isArray()) {
        errorMessage = tr("The JSON data is not an array");
        return false;
    }
    
    QJsonArray jsonArray = jsonDocument.array();
    QMap<QString, QStringList> sites;

    for (auto jsonValue : jsonArray) {
        QJsonObject jsonObject = jsonValue.toObject();
        QString hostname = jsonObject.value("hostname").toString("");

        QStringList ips;
        if (jsonObject.value("ips").isArray()) {
            const QJsonArray ipsArray = jsonObject.value("ips").toArray();
            for (const auto &ipValue : ipsArray) {
                ips.append(ipValue.toString());
            }
        }
        const QString singleIp = jsonObject.value("ip").toString("");
        if (!singleIp.isEmpty()) {
            ips.append(singleIp);
        }
        QString normalizedHostname = normalizeHostname(hostname);
        
        if (!validateHostname(normalizedHostname)) {
            qDebug() << normalizedHostname << " not look like ip adress or domain name";
            continue;
        }

        sites[normalizedHostname].append(ips);
    }
    
    addSites(sites, replaceExisting);

    return true;
}

QByteArray IpSplitTunnelingController::exportSitesToJson() const
{
    QVector<QPair<QString, QStringList>> sites = getCurrentSites();
    QJsonArray jsonArray;
    
    for (const auto &site : sites) {
        QJsonObject jsonObject;
        jsonObject["hostname"] = site.first;

        QJsonArray ipsArray;
        for (const QString &ip : site.second) {
            ipsArray.append(ip);
        }
        jsonObject["ips"] = ipsArray;
        // Keep the legacy "ip" field (first address) for backward compatibility.
        jsonObject["ip"] = site.second.isEmpty() ? QString() : site.second.first();

        jsonArray.append(jsonObject);
    }
    
    QJsonDocument jsonDocument(jsonArray);
    return jsonDocument.toJson();
}

bool IpSplitTunnelingController::importSitesFromText(const QByteArray &data, bool replaceExisting, QString &errorMessage)
{
    errorMessage.clear();
    bool hasWildcards = false;
    const auto lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
    QMap<QString, QStringList> sites;
    QStringList domains;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString entry = lines.at(i).trimmed();
        if (entry.isEmpty())
            continue;

        const QString hostname = siteKey(entry);
        const bool wildcard = hostname.startsWith("*.");
        const bool ip = NetworkUtilities::checkIpSubnetFormat(hostname);
        const QString domain = wildcard ? hostname.mid(2) : hostname;
        const auto suffix = QStringView(domain).sliced(domain.lastIndexOf('.') + 1);
        if (!ip
            && (suffix.size() == domain.size() || suffix.isEmpty() || QUrl::toAce(domain).isEmpty()
                || std::all_of(suffix.cbegin(), suffix.cend(), [](QChar c) { return c.isDigit(); }))) {
            errorMessage = tr("Invalid site on line %1").arg(i + 1);
            return false;
        }
        if (wildcard && m_currentRouteMode != RouteMode::VpnAllExceptSites) {
            errorMessage = tr("Wildcard sites require Directly mode (line %1)").arg(i + 1);
            return false;
        }
        hasWildcards |= wildcard;
        if (!wildcard && !ip && !sites.contains(hostname))
            domains.append(hostname);
        sites.insert(hostname, QStringList());
    }

    if (sites.isEmpty()) {
        errorMessage = tr("The site list is empty");
        return false;
    }
    addSites(sites, replaceExisting);
    for (const auto &domain : domains)
        resolveSite(domain);
    if (hasWildcards)
        errorMessage = tr("Wildcard entries were saved. Routing them requires a client with wildcard support.");
    return true;
}

QByteArray IpSplitTunnelingController::exportSitesToText() const
{
    QByteArray data;
    for (const auto &site : m_sites) {
        data.append(site.first.toUtf8());
        data.append('\n');
    }
    return data;
}
