// Copyright (c) Qv2ray, A Qt frontend for V2Ray. Written in C++.
// This file is part of the Qv2ray VPN client.
//
// Qv2ray, A Qt frontend for V2Ray. Written in C++

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

// Copyright (c) 2024 AmneziaVPN
// This file has been modified for AmneziaVPN
//
// This file is based on the work of the Qv2ray VPN client.
// The original code of the Qv2ray, A Qt frontend for V2Ray. Written in C++ and licensed under GPL3.
//
// The modified version of this file is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this file. If not, see <https://www.gnu.org/licenses/>.

#include <QDebug>
#include <QString>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QStringList>
#include "3rd/QJsonStruct/QJsonIO.hpp"
#include "transfer.h"
#include "serialization.h"

namespace amnezia::serialization::outbounds
{
QJsonObject GenerateFreedomOUT(const QString &domainStrategy, const QString &redirect)
{
    QJsonObject root;
    JADD(domainStrategy, redirect)
    return root;
}

QJsonObject GenerateBlackHoleOUT(bool useHTTP)
{
    QJsonObject root;
    QJsonObject resp;
    resp.insert("type", useHTTP ? "http" : "none");
    root.insert("response", resp);
    return root;
}

QJsonObject GenerateShadowSocksServerOUT(const QString &address, int port, const QString &method, const QString &password)
{
    QJsonObject root;
    JADD(address, port, method, password)
    return root;
}

QJsonObject GenerateShadowSocksOUT(const QList<ShadowSocksServerObject> &_servers)
{
    QJsonObject root;
    QJsonArray x;

    for (const auto &server : _servers)
    {
        x.append(GenerateShadowSocksServerOUT(server.address, server.port, server.method, server.password));
    }

    root.insert("servers", x);
    return root;
}

QJsonObject GenerateHTTPSOCKSOut(const QString &addr, int port, bool useAuth, const QString &username, const QString &password)
{
    QJsonObject root;
    QJsonIO::SetValue(root, addr, "servers", 0, "address");
    QJsonIO::SetValue(root, port, "servers", 0, "port");
    if (useAuth)
    {
        QJsonIO::SetValue(root, username, "servers", 0, "users", 0, "user");
        QJsonIO::SetValue(root, password, "servers", 0, "users", 0, "pass");
    }
    return root;
}

QJsonObject GenerateOutboundEntry(const QString &tag, const QString &protocol, const QJsonObject &settings, const QJsonObject &streamSettings,
                                  const QJsonObject &mux, const QString &sendThrough)
{
    QJsonObject root;
    JADD(sendThrough, protocol, settings, tag, streamSettings, mux)
    return root;
}

QJsonObject GenerateTrojanOUT(const QList<TrojanObject> &_servers)
{
    QJsonObject root;
    QJsonArray x;

    for (const auto &server : _servers)
    {
        x.append(GenerateTrojanServerOUT(server.address, server.port, server.password));
    }

    root.insert("servers", x);
    return root;
}

QJsonObject GenerateTrojanServerOUT(const QString &address, int port, const QString &password)
{
    QJsonObject root;
    JADD(address, port, password)
    return root;
}

void FlattenServerSettings(QJsonObject &xrayConfig)
{
    static const QStringList serverListProtocols = { "trojan", "shadowsocks", "socks", "http" };

    QJsonArray outbounds = xrayConfig.value("outbounds").toArray();
    for (int i = 0; i < outbounds.size(); ++i) {
        QJsonObject outbound = outbounds.at(i).toObject();
        QJsonObject settings = outbound.value("settings").toObject();

        QString listKey;
        if (settings.contains("vnext")) {
            listKey = QStringLiteral("vnext");
        } else if (settings.contains("servers") && serverListProtocols.contains(outbound.value("protocol").toString())) {
            listKey = QStringLiteral("servers");
        } else {
            continue;
        }

        const QJsonArray servers = settings.take(listKey).toArray();
        QJsonObject server = servers.isEmpty() ? QJsonObject() : servers.at(0).toObject();
        const QJsonArray users = server.take("users").toArray();
        const QJsonObject user = users.isEmpty() ? QJsonObject() : users.at(0).toObject();
        if (servers.size() > 1 || users.size() > 1) {
            qWarning() << "Xray outbound" << outbound.value("tag").toString() << "keeps only the first of" << servers.size()
                       << "servers and" << users.size() << "users";
        }

        for (auto it = server.constBegin(); it != server.constEnd(); ++it) {
            settings.insert(it.key(), it.value());
        }
        for (auto it = user.constBegin(); it != user.constEnd(); ++it) {
            settings.insert(it.key(), it.value());
        }

        outbound["settings"] = settings;
        outbounds[i] = outbound;
    }

    if (!outbounds.isEmpty()) {
        xrayConfig["outbounds"] = outbounds;
    }
}

QString FlattenServerSettings(const QString &xrayConfig)
{
    const QJsonDocument document = QJsonDocument::fromJson(xrayConfig.toUtf8());
    if (!document.isObject()) {
        qWarning() << "Xray config is not a JSON object, passing it to the core as is";
        return xrayConfig;
    }

    QJsonObject config = document.object();
    FlattenServerSettings(config);
    return QString::fromUtf8(QJsonDocument(config).toJson(QJsonDocument::Compact));
}

} // namespace amnezia::serialization::outbounds

