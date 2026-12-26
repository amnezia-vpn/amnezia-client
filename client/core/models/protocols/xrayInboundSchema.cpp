#include "xrayInboundSchema.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>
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

        const QMap<QString, Keys> &schema()
        {
            static const QMap<QString, Keys> instance = buildSchema();
            return instance;
        }

        bool isWhole(const QJsonValue &value)
        {
            return value.isDouble() && value.toDouble() == std::floor(value.toDouble());
        }

        int editDistance(const QString &a, const QString &b)
        {
            QList<QList<int>> distance(a.size() + 1, QList<int>(b.size() + 1));
            for (int i = 0; i <= a.size(); ++i) {
                for (int j = 0; j <= b.size(); ++j) {
                    if (i == 0 || j == 0) {
                        distance[i][j] = i + j;
                        continue;
                    }
                    const int replaced = distance[i - 1][j - 1] + (a.at(i - 1) == b.at(j - 1) ? 0 : 1);
                    distance[i][j] = std::min({ distance[i - 1][j] + 1, distance[i][j - 1] + 1, replaced });
                    if (i > 1 && j > 1 && a.at(i - 1) == b.at(j - 2) && a.at(i - 2) == b.at(j - 1)) {
                        distance[i][j] = std::min(distance[i][j], distance[i - 2][j - 2] + 1);
                    }
                }
            }
            return distance[a.size()][b.size()];
        }

        std::optional<int> typoDistance(const QString &key, const QString &known)
        {
            const QString a = key.toLower();
            const QString b = known.toLower();
            const int distance = editDistance(a, b);
            const int shorter = std::min(a.size(), b.size());
            const int longer = std::max(a.size(), b.size());
            const bool onlyLettersAdded = distance == longer - shorter && shorter * 2 >= longer;
            const bool similar = a.contains(b) || distance <= std::max(1, shorter / 3) || onlyLettersAdded;
            return similar ? std::optional<int>(distance) : std::nullopt;
        }

        QString withoutIndexes(QString path)
        {
            static const QRegularExpression index(QStringLiteral("\\[\\d+\\]"));
            return path.replace(index, QStringLiteral("[]"));
        }

        QString joined(const QString &path, const QString &key)
        {
            return path.isEmpty() ? key : path + QLatin1Char('.') + key;
        }

        QString keyWithSameContent(const QJsonValue &value, const QString &path, const QJsonObject &present)
        {
            QJsonObject inner = value.toObject();
            for (const QJsonValue &element : value.toArray()) {
                const QJsonObject object = element.toObject();
                for (auto it = object.begin(); it != object.end(); ++it) {
                    inner.insert(it.key(), it.value());
                }
            }

            const Type type = value.isObject() ? Type::Object : Type::Array;
            QString best;
            int bestCount = 0;
            QStringList plainArrays;
            const Keys *known = keysAt(path);
            for (auto it = known->begin(); it != known->end(); ++it) {
                if (it.value().type != type || present.contains(it.key())) {
                    continue;
                }
                const QString child = joined(path, it.key());
                const Keys *content = keysAt(value.isObject() ? child : child + QStringLiteral("[]"));
                if (!content) {
                    plainArrays.append(it.key());
                    continue;
                }
                const QStringList innerKeys = inner.keys();
                const int count = std::count_if(innerKeys.cbegin(), innerKeys.cend(),
                                                [content](const QString &key) { return content->contains(key); });
                if (count > bestCount) {
                    best = it.key();
                    bestCount = count;
                }
            }
            if (best.isEmpty() && value.isArray() && inner.isEmpty() && plainArrays.size() == 1) {
                return plainArrays.first();
            }
            return best;
        }
    }

    const Keys *keysAt(const QString &path)
    {
        const QMap<QString, Keys> &all = schema();
        const auto it = all.constFind(path);
        return it == all.constEnd() ? nullptr : &it.value();
    }

    bool isKnownAnywhere(const QString &key)
    {
        const QMap<QString, Keys> &all = schema();
        return std::any_of(all.cbegin(), all.cend(), [&key](const Keys &keys) { return keys.contains(key); });
    }

    const Key *keyAt(const QString &path)
    {
        const QString schemaPath = withoutIndexes(path);
        const int dot = schemaPath.lastIndexOf(QLatin1Char('.'));
        const Keys *keys = keysAt(schemaPath.left(std::max(dot, 0)));
        if (!keys) {
            return nullptr;
        }
        const auto it = keys->constFind(schemaPath.mid(dot + 1));
        return it == keys->constEnd() ? nullptr : &it.value();
    }

    bool belongsToOuterLevel(const QString &path, const QString &key)
    {
        QString level = withoutIndexes(path);
        const Keys *own = keysAt(level);
        if (!own || own->contains(key)) {
            return false;
        }
        while (!level.isEmpty()) {
            if (level.endsWith(QLatin1String("[]"))) {
                level.chop(2);
            } else {
                level.truncate(std::max<qsizetype>(level.lastIndexOf(QLatin1Char('.')), 0));
            }
            const Keys *outer = keysAt(level);
            if (outer && outer->contains(key)) {
                return true;
            }
        }
        return false;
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

    IntendedKey intendedKey(const QString &key, const QJsonValue &value, const QString &path, const QJsonObject &present)
    {
        const Keys *known = keysAt(path);
        if (!known) {
            return {};
        }
        IntendedKey closest;
        std::pair<bool, int> closestRank;
        for (auto it = known->begin(); it != known->end(); ++it) {
            const std::optional<int> distance = typoDistance(key, it.key());
            if (it.value().type == Type::Unsupported || !distance) {
                continue;
            }
            const std::pair<bool, int> rank { !value.isNull() && !matches(it.value().type, value), *distance };
            if (closest.name.isEmpty() || rank < closestRank) {
                closest = { it.key() };
                closestRank = rank;
            } else if (rank == closestRank) {
                closest.isOnlyMatch = false;
            }
        }
        if (!closest.name.isEmpty() && present.contains(closest.name)) {
            return {};
        }
        if (closest.name.isEmpty() && (value.isObject() || value.isArray())) {
            return { keyWithSameContent(value, path, present) };
        }
        return closest;
    }

} // namespace amnezia::xrayInboundSchema
