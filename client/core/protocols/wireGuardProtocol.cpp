#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QTcpSocket>
#include <QThread>

#include "wireGuardProtocol.h"
#include "core/utils/networkUtilities.h"

#include "mozilla/localsocketcontroller.h"

WireguardProtocol::WireguardProtocol(const QJsonObject &configuration, QObject *parent)
    : VpnProtocol(configuration, parent)
{
    m_impl.reset(new LocalSocketController());
    connect(m_impl.get(), &ControllerImpl::connected, this,
            [this](const QString &pubkey, const QDateTime &connectionTimestamp) {
                setConnectionState(Vpn::ConnectionState::Connected);
            });
    connect(m_impl.get(), &ControllerImpl::statusUpdated, this,
            [this](const QString& serverIpv4Gateway,
                   const QString& deviceIpv4Address, uint64_t txBytes,
                   uint64_t rxBytes) {
                const QString previousGateway = m_vpnGateway;
                const QString previousLocal = m_vpnLocalAddress;

                if (!serverIpv4Gateway.isEmpty()) {
                    m_vpnGateway = serverIpv4Gateway;
                }
                if (!deviceIpv4Address.isEmpty()) {
                    m_vpnLocalAddress = deviceIpv4Address;
                }

                if ((!m_vpnGateway.isEmpty() && m_vpnGateway != previousGateway) ||
                    (!m_vpnLocalAddress.isEmpty() && m_vpnLocalAddress != previousLocal)) {
                    emit tunnelAddressesUpdated(m_vpnGateway, m_vpnLocalAddress);
                }
            });

    connect(m_impl.get(), &ControllerImpl::disconnected, this,
            [this]() { setConnectionState(Vpn::ConnectionState::Disconnected); });
    m_impl->initialize(nullptr, nullptr);
}

WireguardProtocol::~WireguardProtocol()
{
    WireguardProtocol::stop();
    QThread::msleep(200);
}

void WireguardProtocol::stop()
{
    if (guardStop()) {
        return;
    }
    stopMzImpl();
}

ErrorCode WireguardProtocol::startMzImpl()
{
    QString protocolName = m_rawConfig.value("protocol").toString();
    QJsonObject vpnConfigData = m_rawConfig.value(protocolName + "_config_data").toObject();
    const QString rawTargetHost = vpnConfigData.value(configKey::hostName).toString().trimmed();
    const bool socks5Enabled = vpnConfigData.value(configKey::awgProxyEnabled).toBool(false);

    if (socks5Enabled) {
        vpnConfigData[QStringLiteral("awg_proxy_target_host")] = rawTargetHost;
        const QString proxyHost = vpnConfigData.value(configKey::awgProxyHost).toString().trimmed();
        if (!proxyHost.isEmpty()) {
            const QString resolvedProxy = NetworkUtilities::getIPAddress(proxyHost);
            if (!resolvedProxy.isEmpty()) {
                vpnConfigData[configKey::awgProxyHost] = resolvedProxy;
            }
        }
        const QString resolvedTarget = NetworkUtilities::getIPAddress(rawTargetHost);
        vpnConfigData[configKey::hostName] = resolvedTarget.isEmpty() ? rawTargetHost : resolvedTarget;
    } else {
        vpnConfigData[configKey::hostName] = NetworkUtilities::getIPAddress(rawTargetHost);
    }

    m_rawConfig.insert(protocolName + "_config_data", vpnConfigData);
    m_rawConfig[configKey::hostName] = NetworkUtilities::getIPAddress(m_rawConfig[configKey::hostName].toString());

    m_impl->activate(m_rawConfig);
    return ErrorCode::NoError;
}

ErrorCode WireguardProtocol::stopMzImpl()
{
    m_impl->deactivate();
    return ErrorCode::NoError;
}


ErrorCode WireguardProtocol::start()
{
    resetStopGuard();
    return startMzImpl();
}
