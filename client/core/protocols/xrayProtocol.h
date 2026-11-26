#ifndef XRAYPROTOCOL_H
#define XRAYPROTOCOL_H

#include "QProcess"
#include <QtCore/qsharedpointer.h>
#include <QHostAddress>
#include <QList>

#include "core/utils/errorCodes.h"
#include "core/utils/routeModes.h"
#include "core/utils/commonStructs.h"
#include "core/utils/ipcClient.h"
#include "vpnProtocol.h"

class XrayProtocol : public VpnProtocol
{
public:
    XrayProtocol(const QJsonObject &configuration, QObject *parent = nullptr);
    virtual ~XrayProtocol() override;

    ErrorCode start() override;
    void stop() override;

private:
    ErrorCode setupRouting();
    ErrorCode startTun2Socks();

    QJsonObject m_xrayConfig;
    amnezia::RouteMode m_routeMode;
    QList<QHostAddress> m_dnsServers;
    QString m_remoteAddress;

    QString m_socksUser;
    QString m_socksPassword;
    int m_socksPort = 10808;

    QSharedPointer<IpcProcessInterfaceReplica> m_tun2socksProcess;
    QString m_tun2socksErrorOutput;
    bool m_tun2socksFinished = false;
    int m_tun2socksRetryCount = 0;
    static constexpr int maxTun2SocksRetries = 5;
    static constexpr int maxTun2SocksAdapterRetries = 1;
    static constexpr int tun2socksRetryDelayMs = 400;
    static constexpr int tun2socksAdapterRetryDelayMs = 2000;
    static constexpr int tun2socksShutdownTimeoutMs = 2000;
    static constexpr int tun2socksErrorBufferSize = 4096;

    // Owner token of the shared xray engine; a late stop with a stale token
    // won't kill an engine restarted by another consumer (e.g. the local proxy).
    qint64 m_xrayToken = 0;
};

#endif // XRAYPROTOCOL_H
