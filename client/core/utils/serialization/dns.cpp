#include "serialization.h"

#include <QDebug>
#include <QHostAddress>
#include <QJsonArray>
#include <QSet>

#include <algorithm>

namespace amnezia::serialization::dns
{

    namespace
    {
        const QString builtinDnsTag = QStringLiteral("builtin-dns");
        const QString builtinDnsOutboundTag = QStringLiteral("builtin-dns-out");
        const QString defaultSocksTag = QStringLiteral("socks-in");
        const QString defaultProxyTag = QStringLiteral("proxy");

        QStringList stringListOf(const QJsonValue &value)
        {
            QStringList out;
            if (value.isArray()) {
                for (const QJsonValue &item : value.toArray()) {
                    out << item.toString().trimmed();
                }
            } else {
                for (const QString &item : value.toString().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                    out << item.trimmed();
                }
            }
            return out;
        }

        bool routesAllInboundTraffic(const QJsonObject &rule)
        {
            static const QSet<QString> nonSelectorKeys = { "type",       "inboundTag", "outboundTag",
                                                           "balancerTag", "ruleTag",    "network" };
            for (const QString &key : rule.keys()) {
                if (!nonSelectorKeys.contains(key)) {
                    return false;
                }
            }
            return true;
        }

        bool affectsInbound(const QJsonObject &rule, const QString &inboundTag)
        {
            if (!rule.contains("inboundTag")) {
                return true;
            }
            return !inboundTag.isEmpty() && stringListOf(rule.value("inboundTag")).contains(inboundTag);
        }

        bool portListContains(const QJsonValue &ports, int port)
        {
            if (ports.isDouble()) {
                return ports.toInt() == port;
            }
            for (const QString &item : ports.toString().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                const QStringList bounds = item.trimmed().split(QLatin1Char('-'));
                const int from = bounds.first().toInt();
                const int to = bounds.last().toInt();
                if (port >= from && port <= to) {
                    return true;
                }
            }
            return false;
        }

        bool isPrivateAddress(const QHostAddress &address)
        {
            static const QStringList privateSubnets = { "0.0.0.0/8",      "10.0.0.0/8",     "100.64.0.0/10", "127.0.0.0/8",
                                                        "169.254.0.0/16", "172.16.0.0/12",  "192.0.0.0/24",  "192.168.0.0/16",
                                                        "198.18.0.0/15",  "224.0.0.0/3",    "::/127",        "fc00::/7",
                                                        "fe80::/10",      "ff00::/8" };
            for (const QString &subnet : privateSubnets) {
                if (address.isInSubnet(QHostAddress::parseSubnet(subnet))) {
                    return true;
                }
            }
            return false;
        }

        bool ipEntryMayMatch(const QString &entry, const QList<QHostAddress> &dnsServers)
        {
            if (entry == QLatin1String("geoip:private")) {
                return std::any_of(dnsServers.begin(), dnsServers.end(), isPrivateAddress);
            }
            const QPair<QHostAddress, int> subnet = entry.contains(QLatin1Char('/'))
                    ? QHostAddress::parseSubnet(entry)
                    : QPair<QHostAddress, int>(QHostAddress(entry), -1);
            if (subnet.first.isNull()) {
                return true;
            }
            return std::any_of(dnsServers.begin(), dnsServers.end(), [&subnet](const QHostAddress &server) {
                return subnet.second < 0 ? server == subnet.first : server.isInSubnet(subnet);
            });
        }

        bool cannotMatchDnsQuery(const QJsonObject &rule, const QList<QHostAddress> &dnsServers)
        {
            if (rule.contains("domain") || rule.contains("domains") || rule.contains("protocol")) {
                return true;
            }
            if (rule.contains("network") && !stringListOf(rule.value("network")).contains(QLatin1String("udp"))) {
                return true;
            }
            if (rule.contains("port") && !portListContains(rule.value("port"), 53)) {
                return true;
            }
            if (rule.contains("ip")) {
                const QStringList entries = stringListOf(rule.value("ip"));
                return std::none_of(entries.begin(), entries.end(),
                                    [&dnsServers](const QString &entry) { return ipEntryMayMatch(entry, dnsServers); });
            }
            return false;
        }

        bool isProxyOutbound(const QJsonObject &outbound)
        {
            static const QSet<QString> nonProxyProtocols = { "freedom", "blackhole", "dns", "loopback" };
            return !nonProxyProtocols.contains(outbound.value("protocol").toString());
        }

        int indexOfOutbound(const QJsonArray &outbounds, const QString &tag)
        {
            for (int i = 0; i < outbounds.size(); ++i) {
                if (outbounds.at(i).toObject().value("tag").toString() == tag) {
                    return i;
                }
            }
            return -1;
        }

        QSet<QString> usedTags(const QJsonArray &inbounds, const QJsonArray &outbounds)
        {
            QSet<QString> tags;
            for (const QJsonArray &entries : { inbounds, outbounds }) {
                for (const QJsonValue &value : entries) {
                    const QString tag = value.toObject().value("tag").toString();
                    if (!tag.isEmpty()) {
                        tags.insert(tag);
                    }
                }
            }
            return tags;
        }

        QString takeUniqueTag(const QString &base, QSet<QString> &used)
        {
            QString tag = base;
            for (int suffix = 2; used.contains(tag); ++suffix) {
                tag = QStringLiteral("%1-%2").arg(base).arg(suffix);
            }
            used.insert(tag);
            return tag;
        }
    }

    void RouteSocksDnsToBuiltinResolver(QJsonObject &xrayConfig, const QStringList &dnsServers)
    {
        if (dnsServers.isEmpty()) {
            return;
        }
        if (xrayConfig.contains("dns")) {
            qInfo() << "Builtin DNS is off: the config has its own dns section";
            return;
        }
        QList<QHostAddress> dnsServerAddresses;
        for (const QString &server : dnsServers) {
            dnsServerAddresses << QHostAddress(server);
        }

        QJsonArray inbounds = xrayConfig.value("inbounds").toArray();
        const int socksIdx = inbounds::IndexOfSocksInbound(inbounds);
        QJsonArray outbounds = xrayConfig.value("outbounds").toArray();
        if (socksIdx < 0 || outbounds.isEmpty()) {
            return;
        }

        QSet<QString> tags = usedTags(inbounds, outbounds);

        QJsonObject socksInbound = inbounds.at(socksIdx).toObject();
        QString socksTag = socksInbound.value("tag").toString();

        QJsonObject routing = xrayConfig.value("routing").toObject();
        QJsonArray rules = routing.value("rules").toArray();

        int proxyIdx = 0;
        for (int ruleIdx = 0; ruleIdx < rules.size(); ++ruleIdx) {
            const QJsonObject rule = rules.at(ruleIdx).toObject();
            if (!affectsInbound(rule, socksTag) || cannotMatchDnsQuery(rule, dnsServerAddresses)) {
                continue;
            }
            if (!routesAllInboundTraffic(rule) || rule.contains("balancerTag")) {
                qInfo() << "Builtin DNS is off: routing rule" << ruleIdx << "may catch DNS traffic";
                return;
            }
            proxyIdx = indexOfOutbound(outbounds, rule.value("outboundTag").toString());
            break;
        }

        if (proxyIdx < 0) {
            qInfo() << "Builtin DNS is off: routing rule points to an unknown outbound";
            return;
        }
        QJsonObject proxyOutbound = outbounds.at(proxyIdx).toObject();
        if (!isProxyOutbound(proxyOutbound)) {
            qInfo() << "Builtin DNS is off: DNS traffic goes to a" << proxyOutbound.value("protocol").toString()
                    << "outbound";
            return;
        }
        QString proxyTag = proxyOutbound.value("tag").toString();
        if (proxyTag.isEmpty()) {
            proxyTag = takeUniqueTag(defaultProxyTag, tags);
            proxyOutbound["tag"] = proxyTag;
            outbounds[proxyIdx] = proxyOutbound;
        }

        if (socksTag.isEmpty()) {
            socksTag = takeUniqueTag(defaultSocksTag, tags);
            socksInbound["tag"] = socksTag;
            inbounds[socksIdx] = socksInbound;
            xrayConfig["inbounds"] = inbounds;
        }

        const QString dnsOutboundTag = takeUniqueTag(builtinDnsOutboundTag, tags);
        const QString dnsTag = takeUniqueTag(builtinDnsTag, tags);

        const QJsonArray dnsOutboundRules = {
            QJsonObject { { "action", "hijack" }, { "qType", "1,28" } },
            QJsonObject { { "action", "return" }, { "qType", "64,65" } },
            QJsonObject { { "action", "direct" } },
        };
        const QJsonObject dialThroughProxy { { "sockopt", QJsonObject { { "dialerProxy", proxyTag } } } };
        outbounds.append(QJsonObject { { "protocol", "dns" },
                                       { "tag", dnsOutboundTag },
                                       { "settings", QJsonObject { { "rules", dnsOutboundRules } } },
                                       { "streamSettings", dialThroughProxy } });
        xrayConfig["outbounds"] = outbounds;

        rules.prepend(QJsonObject {
                { "type", "field" }, { "inboundTag", QJsonArray { dnsTag } }, { "outboundTag", proxyTag } });
        rules.prepend(QJsonObject { { "type", "field" },
                                    { "inboundTag", QJsonArray { socksTag } },
                                    { "ip", QJsonArray::fromStringList(dnsServers) },
                                    { "port", "53" },
                                    { "network", "udp" },
                                    { "outboundTag", dnsOutboundTag } });
        routing["rules"] = rules;
        xrayConfig["routing"] = routing;

        xrayConfig["dns"] = QJsonObject { { "tag", dnsTag }, { "servers", QJsonArray::fromStringList(dnsServers) } };
    }

} // namespace amnezia::serialization::dns
