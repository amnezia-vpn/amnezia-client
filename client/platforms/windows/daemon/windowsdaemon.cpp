/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "windowsdaemon.h"

#include <iphlpapi.h>
#include <Windows.h>
#include <qassert.h>

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLocalSocket>
#include <QNetworkInterface>
#include <QTextStream>
#include <QtGlobal>

#include "daemon/daemonerrors.h"
#include "dnsutilswindows.h"
#include "leakdetector.h"
#include "logger.h"
#include "platforms/windows/daemon/windowsfirewall.h"
#include "platforms/windows/daemon/windowssplittunnel.h"
#include "platforms/windows/windowscommons.h"
#include "windowsfirewall.h"

#include "core/utils/networkUtilities.h"

namespace {
Logger logger("WindowsDaemon");

// Never wins for ordinary sockets, so only the sockets the split tunnel
// driver binds to the VPN address leave through it.
constexpr ULONG VPN_FALLBACK_ROUTE_METRIC = 9000;

MIB_IPFORWARD_ROW2 vpnFallbackRoute(int vpnAdapterIndex, const QString& nextHop) {
  MIB_IPFORWARD_ROW2 route;
  InitializeIpForwardEntry(&route);
  route.InterfaceIndex = vpnAdapterIndex;
  route.DestinationPrefix.Prefix.si_family = AF_INET;
  route.DestinationPrefix.PrefixLength = 0;
  route.NextHop.si_family = AF_INET;
  if (!nextHop.isEmpty()) {
    InetPtonA(AF_INET, qPrintable(nextHop), &route.NextHop.Ipv4.sin_addr);
  }
  route.Metric = VPN_FALLBACK_ROUTE_METRIC;
  route.Protocol = MIB_IPPROTO_NETMGMT;
  return route;
}
}  // namespace

WindowsDaemon::WindowsDaemon() : Daemon(nullptr) {
  MZ_COUNT_CTOR(WindowsDaemon);
  m_firewallManager = WindowsFirewall::create(this);
  Q_ASSERT(m_firewallManager != nullptr);

  m_wgutils = WireguardUtilsWindows::create(m_firewallManager, this);
  m_dnsutils = new DnsUtilsWindows(this);
  m_splitTunnelManager = WindowsSplitTunnel::create(m_firewallManager);

  connect(m_wgutils.get(), &WireguardUtilsWindows::backendFailure, this,
          &WindowsDaemon::monitorBackendFailure);
  connect(this, &WindowsDaemon::activationFailure,
          [this]() { m_firewallManager->disableKillSwitch(); });
}

WindowsDaemon::~WindowsDaemon() {
  MZ_COUNT_DTOR(WindowsDaemon);
  logger.debug() << "Daemon released";
}

void WindowsDaemon::prepareActivation(const InterfaceConfig& config, int inetAdapterIndex) {
  // Before creating the interface we need to check which adapter
  // routes to the server endpoint
  if (inetAdapterIndex == 0) {
      auto serveraddr = QHostAddress(config.m_serverIpv4AddrIn);
      m_inetAdapterIndex = NetworkUtilities::AdapterIndexTo(serveraddr);
  } else {
      m_inetAdapterIndex = inetAdapterIndex;
  }
}

void WindowsDaemon::activateSplitTunnel(const InterfaceConfig& config, int vpnAdapterIndex) {
  applySplitTunnel(config, vpnAdapterIndex, config.m_serverIpv4Gateway);
}

bool WindowsDaemon::applySplitTunnel(const InterfaceConfig& config, int vpnAdapterIndex,
                                     const QString& vpnGateway) {
  const bool vpnOnlyForwardApps = !config.m_vpnEnabledApps.isEmpty();
  const QStringList& apps = vpnOnlyForwardApps ? config.m_vpnEnabledApps : config.m_vpnDisabledApps;

  if (m_splitTunnelManager == nullptr) {
    if (apps.isEmpty()) {
      return true;
    }
    // The Client has sent us a list of disabled apps, but we failed
    // to init the the split tunnel driver.
    // So let the client know this was not possible
    logger.error() << "Split tunnel manager is not initialized";
    emit backendFailure(DaemonError::ERROR_SPLIT_TUNNEL_INIT_FAILURE);
    return false;
  }

  if (apps.isEmpty()) {
    deactivateSplitTunnel();
    return true;
  }
  if (!m_splitTunnelManager->start(m_inetAdapterIndex, vpnAdapterIndex, vpnOnlyForwardApps)) {
    logger.error() << "Failed to start split tunnel";
    emit backendFailure(DaemonError::ERROR_SPLIT_TUNNEL_START_FAILURE);
    return false;
  }
  if (!m_splitTunnelManager->setApps(apps)) {
    logger.error() << "Failed to apply split tunnel app rules";
    emit backendFailure(DaemonError::ERROR_SPLIT_TUNNEL_EXCLUDE_FAILURE);
    return false;
  }
  if (!m_splitTunnelManager->isRunning()) {
    logger.error() << "Split tunnel did not reach running state";
    emit backendFailure(DaemonError::ERROR_SPLIT_TUNNEL_START_FAILURE);
    return false;
  }
  if (vpnOnlyForwardApps && !addVpnFallbackRoute(vpnAdapterIndex, vpnGateway)) {
    emit backendFailure(DaemonError::ERROR_SPLIT_TUNNEL_START_FAILURE);
    return false;
  }
  return true;
}

void WindowsDaemon::deactivateSplitTunnel() {
  if (m_splitTunnelManager) {
    m_splitTunnelManager->stop();
  }
  deleteVpnFallbackRoute();
}

bool WindowsDaemon::addVpnFallbackRoute(int vpnAdapterIndex, const QString& vpnGateway) {
  MIB_IPFORWARD_ROW2 route = vpnFallbackRoute(vpnAdapterIndex, vpnGateway);
  const DWORD result = CreateIpForwardEntry2(&route);
  if (result != NO_ERROR && result != ERROR_OBJECT_ALREADY_EXISTS) {
    logger.error() << "Failed to create VPN fallback route, result:" << result;
    return false;
  }
  m_vpnFallbackRoute = route;
  return true;
}

void WindowsDaemon::deleteVpnFallbackRoute() {
  if (!m_vpnFallbackRoute) {
    return;
  }
  const DWORD result = DeleteIpForwardEntry2(&*m_vpnFallbackRoute);
  if (result != NO_ERROR && result != ERROR_NOT_FOUND) {
    logger.warning() << "Failed to delete VPN fallback route, result:" << result;
  }
  m_vpnFallbackRoute.reset();
}

bool WindowsDaemon::run(Op op, const InterfaceConfig& config) {
  if (op == Down) {
    deactivateSplitTunnel();
    return true;
  }
  return applySplitTunnel(config, WindowsCommons::VPNAdapterIndex(), {});
}

void WindowsDaemon::monitorBackendFailure() {
  logger.warning() << "Tunnel service is down";

  emit backendFailure();
  deactivate();
}
