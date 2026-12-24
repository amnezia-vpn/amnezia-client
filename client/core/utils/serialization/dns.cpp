#include "serialization.h"

#include <QJsonArray>
#include <QSet>

namespace amnezia::serialization::dns
{

    namespace
    {
        const QString builtinDnsTag = QStringLiteral("builtin-dns");
        const QString builtinDnsOutboundTag = QStringLiteral("builtin-dns-out");
        const QString defaultSocksTag = QStringLiteral("socks-in");
        const QString defaultProxyTag = QStringLiteral("proxy");

        bool routesWholeInbound(const QJsonObject &rule, const QString &inboundTag)
        {
            static const QSet<QString> nonSelectorKeys = { "type", "inboundTag", "outboundTag", "balancerTag", "ruleTag" };
            for (const QString &key : rule.keys()) {
                if (!nonSelectorKeys.contains(key)) {
                    return false;
                }
            }
            return rule.value("inboundTag").toArray().contains(inboundTag);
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
        if (dnsServers.isEmpty() || xrayConfig.contains("dns")) {
            return;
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

        QString proxyTag;
        if (!socksTag.isEmpty()) {
            for (const QJsonValue &value : rules) {
                const QJsonObject rule = value.toObject();
                if (!routesWholeInbound(rule, socksTag)) {
                    continue;
                }
                if (rule.contains("balancerTag")) {
                    return;
                }
                proxyTag = rule.value("outboundTag").toString();
                break;
            }
        }

        if (proxyTag.isEmpty()) {
            QJsonObject defaultOutbound = outbounds.first().toObject();
            if (defaultOutbound.value("protocol").toString() == QLatin1String("dns")) {
                return;
            }
            proxyTag = defaultOutbound.value("tag").toString();
            if (proxyTag.isEmpty()) {
                proxyTag = takeUniqueTag(defaultProxyTag, tags);
                defaultOutbound["tag"] = proxyTag;
                outbounds[0] = defaultOutbound;
            }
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
                                    { "port", "53" },
                                    { "outboundTag", dnsOutboundTag } });
        routing["rules"] = rules;
        xrayConfig["routing"] = routing;

        xrayConfig["dns"] = QJsonObject { { "tag", dnsTag }, { "servers", QJsonArray::fromStringList(dnsServers) } };
    }

} // namespace amnezia::serialization::dns
