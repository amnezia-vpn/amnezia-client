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
                proxyTag = defaultProxyTag;
                defaultOutbound["tag"] = proxyTag;
                outbounds[0] = defaultOutbound;
            }
        }

        if (socksTag.isEmpty()) {
            socksTag = defaultSocksTag;
            socksInbound["tag"] = socksTag;
            inbounds[socksIdx] = socksInbound;
            xrayConfig["inbounds"] = inbounds;
        }

        const QJsonArray dnsOutboundRules = {
            QJsonObject { { "action", "hijack" }, { "qType", "1,28" } },
            QJsonObject { { "action", "return" }, { "qType", "64,65" } },
            QJsonObject { { "action", "direct" } },
        };
        outbounds.append(QJsonObject { { "protocol", "dns" },
                                       { "tag", builtinDnsOutboundTag },
                                       { "settings", QJsonObject { { "rules", dnsOutboundRules } } },
                                       { "proxySettings", QJsonObject { { "tag", proxyTag } } } });
        xrayConfig["outbounds"] = outbounds;

        rules.prepend(QJsonObject {
                { "type", "field" }, { "inboundTag", QJsonArray { builtinDnsTag } }, { "outboundTag", proxyTag } });
        rules.prepend(QJsonObject { { "type", "field" },
                                    { "inboundTag", QJsonArray { socksTag } },
                                    { "port", "53" },
                                    { "outboundTag", builtinDnsOutboundTag } });
        routing["rules"] = rules;
        xrayConfig["routing"] = routing;

        xrayConfig["dns"] =
                QJsonObject { { "tag", builtinDnsTag }, { "servers", QJsonArray::fromStringList(dnsServers) } };
    }

} // namespace amnezia::serialization::dns
