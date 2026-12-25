#include "xrayInboundSchema.h"

#include <QStringList>

#include <cmath>
#include <initializer_list>
#include <utility>

namespace amnezia::xrayInboundSchema
{

    namespace
    {
        Keys keys(std::initializer_list<std::pair<Type, const char *>> groups)
        {
            Keys result;
            for (const auto &[type, names] : groups) {
                for (const QString &name : QString::fromLatin1(names).split(QLatin1Char(' '))) {
                    result.insert(name.section(QLatin1Char('='), 0, 0), { type, name.section(QLatin1Char('='), 1) });
                }
            }
            return result;
        }

        QMap<QString, Keys> buildSchema()
        {
            const Keys sniffing = keys({ { Type::Bool, "enabled metadataOnly routeOnly" },
                                         { Type::StringList, "destOverride domainsExcluded ipsExcluded" } });
            const Keys fallbackLimit = keys({ { Type::Unsigned, "afterBytes bytesPerSec burstBytesPerSec" } });
            const Keys raw = keys({ { Type::Bool, "acceptProxyProtocol" }, { Type::Object, "header" } });
            const Keys rawHeader = keys({ { Type::String, "type" }, { Type::Object, "request response" } });

            return {
                { "",
                  keys({ { Type::Any, "port" },
                         { Type::String, "protocol listen tag" },
                         { Type::Object, "settings streamSettings sniffing" } }) },
                { "sniffing", sniffing },
                { "settings",
                  keys({ { Type::String, "decryption" },
                         { Type::Array, "clients fallbacks testseed" },
                         { Type::Unsupported, "users=clients flow=clients[].flow" } }) },
                { "settings.clients[]",
                  keys({ { Type::String, "id flow email encryption padding" },
                         { Type::Unsigned, "level xorMode seconds testpre" },
                         { Type::Array, "testseed" },
                         { Type::Object, "account reverse" } }) },
                { "settings.clients[].reverse", keys({ { Type::String, "tag" }, { Type::Object, "sniffing" } }) },
                { "settings.clients[].reverse.sniffing", sniffing },
                { "settings.fallbacks[]",
                  keys({ { Type::String, "name alpn path type" }, { Type::Unsigned, "xver" }, { Type::Any, "dest" } }) },
                { "streamSettings",
                  keys({ { Type::String, "network security" },
                         { Type::Object,
                           "realitySettings tlsSettings rawSettings tcpSettings xhttpSettings kcpSettings grpcSettings "
                           "wsSettings httpupgradeSettings hysteriaSettings masqueSettings xdriveSettings sockopt" },
                         { Type::Unsupported, "method=network splithttpSettings=xhttpSettings finalmask" } }) },
                { "streamSettings.rawSettings", raw },
                { "streamSettings.rawSettings.header", rawHeader },
                { "streamSettings.tcpSettings", raw },
                { "streamSettings.tcpSettings.header", rawHeader },
                { "streamSettings.realitySettings",
                  keys({ { Type::Any, "target dest" },
                         { Type::String,
                           "masterKeyLog type privateKey minClientVer maxClientVer mldsa65Seed fingerprint serverName "
                           "password publicKey shortId mldsa65Verify spiderX" },
                         { Type::Bool, "show" },
                         { Type::Unsigned, "xver maxTimeDiff" },
                         { Type::Array, "serverNames shortIds" },
                         { Type::Object, "limitFallbackUpload limitFallbackDownload" } }) },
                { "streamSettings.realitySettings.limitFallbackUpload", fallbackLimit },
                { "streamSettings.realitySettings.limitFallbackDownload", fallbackLimit },
                { "streamSettings.tlsSettings",
                  keys({ { Type::String,
                           "serverName minVersion maxVersion cipherSuites fingerprint masterKeyLog "
                           "pinnedPeerCertSha256 verifyPeerCertByName echServerKeys echConfigList" },
                         { Type::Bool,
                           "allowInsecure enableSessionResumption disableSystemRoot rejectUnknownSni useSystemCA" },
                         { Type::StringList, "alpn curvePreferences" },
                         { Type::Array, "certificates" },
                         { Type::Object, "echSockopt" } }) },
                { "streamSettings.tlsSettings.certificates[]",
                  keys({ { Type::String, "certificateFile keyFile usage" },
                         { Type::Bool, "oneTimeLoading buildChain" },
                         { Type::Unsigned, "ocspStapling" },
                         { Type::Array, "certificate key" } }) },
                { "streamSettings.xhttpSettings",
                  keys({ { Type::String,
                           "host path mode xPaddingKey xPaddingHeader xPaddingPlacement xPaddingMethod "
                           "uplinkHTTPMethod sessionIDPlacement sessionIDKey sessionIDTable seqPlacement seqKey "
                           "uplinkDataPlacement uplinkDataKey" },
                         { Type::Bool, "xPaddingObfsMode noGRPCHeader noSSEHeader" },
                         { Type::Object, "headers xmux downloadSettings h2Params" },
                         { Type::Any,
                           "xPaddingBytes sessionIDLength uplinkChunkSize scMaxEachPostBytes scMinPostsIntervalMs "
                           "scMaxBufferedPosts scStreamUpServerSecs serverMaxHeaderBytes" },
                         { Type::Unsupported, "extra=xhttpSettings" } }) },
                { "streamSettings.xhttpSettings.xmux",
                  keys({ { Type::Any,
                           "maxConcurrency maxConnections cMaxReuseTimes hMaxRequestTimes hMaxReusableSecs "
                           "hKeepAlivePeriod" } }) },
                { "streamSettings.kcpSettings",
                  keys({ { Type::Any, "mtu tti uplinkCapacity downlinkCapacity cwndMultiplier maxSendingWindow" },
                         { Type::Unsupported, "seed header" } }) },
                { "streamSettings.sockopt",
                  keys({ { Type::String, "tproxy domainStrategy dialerProxy tcpCongestion interface addressPortStrategy" },
                         { Type::Bool, "acceptProxyProtocol penetrate v6only tcpMptcp" },
                         { Type::Integer,
                           "mark tcpKeepAliveInterval tcpKeepAliveIdle tcpWindowClamp tcpMaxSeg tcpUserTimeout" },
                         { Type::Any, "tcpFastOpen trustedXForwardedFor" },
                         { Type::Array, "customSockopt" },
                         { Type::Object, "happyEyeballs" } }) },
                { "streamSettings.sockopt.customSockopt[]",
                  keys({ { Type::String, "system network level opt value type" } }) },
                { "streamSettings.sockopt.happyEyeballs",
                  keys({ { Type::Any, "prioritizeIPv6 tryDelayMs interleave maxConcurrentTry" } }) },
            };
        }

        bool isWhole(const QJsonValue &value)
        {
            return value.isDouble() && value.toDouble() == std::floor(value.toDouble());
        }

        bool containsInOrder(const QString &text, const QString &letters)
        {
            qsizetype found = 0;
            for (const QChar c : text) {
                if (found < letters.size() && c == letters.at(found)) {
                    ++found;
                }
            }
            return found == letters.size();
        }

        bool isSimilar(const QString &key, const QString &known)
        {
            const QString a = key.toLower();
            const QString b = known.toLower();
            if (a.size() * 2 < b.size()) {
                return false;
            }
            return b.contains(a) || a.contains(b) || containsInOrder(b, a)
                    || (containsInOrder(a, b) && b.size() * 2 >= a.size());
        }
    }

    const Keys *keysAt(const QString &path)
    {
        static const QMap<QString, Keys> schema = buildSchema();
        const auto it = schema.constFind(path);
        return it == schema.constEnd() ? nullptr : &it.value();
    }

    bool matches(Type type, const QJsonValue &value)
    {
        switch (type) {
        case Type::Any:
        case Type::Unsupported: return true;
        case Type::String: return value.isString();
        case Type::Bool: return value.isBool();
        case Type::Integer: return isWhole(value);
        case Type::Unsigned: return isWhole(value) && value.toDouble() >= 0;
        case Type::Object: return value.isObject();
        case Type::Array: return value.isArray();
        case Type::StringList: return value.isString() || value.isArray();
        }
        return true;
    }

    QString similarKey(const QString &key, const Keys &known, const QJsonObject &present)
    {
        QString closest;
        for (auto it = known.begin(); it != known.end(); ++it) {
            if (it.value().type == Type::Unsupported || present.contains(it.key()) || !isSimilar(key, it.key())) {
                continue;
            }
            if (closest.isEmpty() || qAbs(it.key().size() - key.size()) < qAbs(closest.size() - key.size())) {
                closest = it.key();
            }
        }
        return closest;
    }

} // namespace amnezia::xrayInboundSchema
