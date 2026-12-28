#include "xtunController.h"

#include <QDebug>

#include <optional>
#include <string>
#include <vector>

#ifdef Q_OS_MACOS
    #include <unistd.h>
#endif

#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
    #include <QCoreApplication>
    #include <QDir>

    #include <windows.h>
#endif

using namespace amnezia;

namespace
{
    const std::vector<std::string> tunnelAddresses = { "172.19.0.1/30", "fdfe:dcba:9876::1/126" };

    std::vector<std::string> toStdStrings(const QStringList &list)
    {
        std::vector<std::string> result;
        result.reserve(list.size());
        for (const QString &item : list) {
            result.push_back(item.toStdString());
        }
        return result;
    }

    std::vector<const char *> toArgv(const std::vector<std::string> &items)
    {
        std::vector<const char *> argv;
        argv.reserve(items.size() + 1);
        for (const std::string &item : items) {
            argv.push_back(item.c_str());
        }
        argv.push_back(nullptr);
        return argv;
    }

    std::optional<libxtun_proxy_proto> proxyProto(XtunProto proto)
    {
        switch (proto) {
        case XtunProto::Awg: return LIBXTUN_PROXY_PROTO_AWG;
        case XtunProto::Xray: return LIBXTUN_PROXY_PROTO_XRAY;
        case XtunProto::None: return std::nullopt;
        }
        return std::nullopt;
    }

    libxtun_killswitch_mode xtunKillSwitchMode(KillSwitchMode mode)
    {
        switch (mode) {
        case KillSwitchMode::Soft: return LIBXTUN_KILLSWITCH_MODE_SOFT;
        case KillSwitchMode::Hard: return LIBXTUN_KILLSWITCH_MODE_HARD;
        case KillSwitchMode::Disabled: return LIBXTUN_KILLSWITCH_MODE_DISABLED;
        }
        return LIBXTUN_KILLSWITCH_MODE_DISABLED;
    }

    TunnelStatus tunnelStatus(int status)
    {
        switch (status) {
        case LIBXTUN_STATUS_CONNECTED: return TunnelStatus::Connected;
        case LIBXTUN_STATUS_NO_NETWORK: return TunnelStatus::NoNetwork;
        default: return TunnelStatus::Disconnected;
        }
    }

#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
    const QString splitTunnelServiceName = QStringLiteral("AmneziaVPNSplitTunnel");

    QStringList excludedAppPaths(const TunnelConfig &config)
    {
        if (static_cast<AppsRouteMode>(config.appsRouteMode()) == AppsRouteMode::VpnAllExceptApps) {
            return config.apps();
        }
        if (!config.apps().isEmpty()) {
            qWarning() << "XtunController: xtun supports only excluding apps from the VPN";
        }
        return {};
    }

    void installSplitTunnelDriver()
    {
        const SC_HANDLE manager = ::OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CREATE_SERVICE);
        if (!manager) {
            qWarning() << "XtunController: failed to open the service manager:" << ::GetLastError();
            return;
        }

        const QString driverPath =
                QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/mullvad-split-tunnel.sys");
        const SC_HANDLE service = ::CreateServiceW(
                manager, reinterpret_cast<LPCWSTR>(splitTunnelServiceName.utf16()), L"Amnezia Split Tunnel Service",
                SERVICE_QUERY_STATUS, SERVICE_KERNEL_DRIVER, SERVICE_DEMAND_START, SERVICE_ERROR_NORMAL,
                reinterpret_cast<LPCWSTR>(driverPath.utf16()), nullptr, nullptr, nullptr, nullptr, nullptr);
        if (service) {
            ::CloseServiceHandle(service);
        } else if (const DWORD error = ::GetLastError(); error != ERROR_SERVICE_EXISTS) {
            qWarning() << "XtunController: failed to install the split tunnel driver:" << error;
        }
        ::CloseServiceHandle(manager);
    }
#endif

    ErrorCode errorCode(int xtunError)
    {
        switch (xtunError) {
        case LIBXTUN_ERR_UNSUPPORTED: return ErrorCode::NotImplementedError;
        case LIBXTUN_ERR_DRIVER_UNAVAILABLE: return ErrorCode::TunDriverUnavailable;
        case LIBXTUN_ERR_DEVICE_CREATE: return ErrorCode::TunDeviceCreateFailed;
        case LIBXTUN_ERR_KILLSWITCH: return ErrorCode::KillSwitchFailed;
        case LIBXTUN_ERR_DNS: return ErrorCode::DnsConfigurationFailed;
        case LIBXTUN_ERR_SPLIT_BUSY: return ErrorCode::SplitTunnelBusy;
        case LIBXTUN_ERR_SPLIT_DRIVER: return ErrorCode::SplitTunnelDriverFailed;
        case LIBXTUN_ERR_ACCESS_DENIED: return ErrorCode::VpnAccessDenied;
        default: return ErrorCode::InternalError;
        }
    }
}

XtunController::Proxy::~Proxy()
{
    libxtun_proxy_free(&handle);
}

XtunController::XtunController(QObject *parent) : QObject(parent)
{
    m_tunnel.loghandler = &XtunController::onTunnelLog;
}

XtunController::~XtunController()
{
    down();
}

ErrorCode XtunController::up(const TunnelConfig &config)
{
    down();

    std::unique_ptr<Proxy> proxy;
    if (const ErrorCode error = createProxy(config, proxy); error != ErrorCode::NoError) {
        return error;
    }

    const std::vector<std::string> dnsServers = toStdStrings(config.dnsServers());
    const std::vector<std::string> allowedDnsServers = toStdStrings(config.allowedDnsServers());
    const std::vector<const char *> dnsArgv = toArgv(dnsServers);
    const std::vector<const char *> allowedDnsArgv = toArgv(allowedDnsServers);
    const std::vector<const char *> tunnelAddressesArgv = toArgv(tunnelAddresses);

    libxtun_tunnel_opts opts {};
    opts.size = sizeof(opts);
    opts.dns = dnsArgv.data();
    opts.dns_exceptions = allowedDnsArgv.data();
    opts.killswitch_mode = xtunKillSwitchMode(static_cast<KillSwitchMode>(config.killSwitchMode()));
    opts.if_addrs = tunnelAddressesArgv.data();
    opts.mtu = config.mtu();
#ifdef Q_OS_MACOS
    opts.macos_group = static_cast<int>(::getegid());
#endif

#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
    const std::vector<std::string> excludedApps = toStdStrings(excludedAppPaths(config));
    const std::vector<const char *> excludedAppsArgv = toArgv(excludedApps);
    const std::string splitServiceName = splitTunnelServiceName.toStdString();
    if (!excludedApps.empty()) {
        installSplitTunnelDriver();
        opts.excluded_apps = excludedAppsArgv.data();
        opts.split_service_name = splitServiceName.c_str();
    }
#else
    if (!config.apps().isEmpty()) {
        qWarning() << "XtunController::up: xtun supports app split tunneling only on Windows x64";
    }
#endif

    if (const int error = libxtun_tunnel_new(&m_tunnel, &opts); error != LIBXTUN_OK) {
        qCritical() << "XtunController::up: failed to create tunnel:" << libxtun_strerror(error);
        return errorCode(error);
    }

    if (const ErrorCode error = attachProxy(std::move(proxy)); error != ErrorCode::NoError) {
        return error;
    }

    return ErrorCode::NoError;
}

ErrorCode XtunController::switchProxy(const TunnelConfig &config)
{
    if (!m_tunnel.handle) {
        qWarning() << "XtunController::switchProxy: the tunnel is not running";
        return ErrorCode::InternalError;
    }

    std::unique_ptr<Proxy> proxy;
    if (const ErrorCode error = createProxy(config, proxy); error != ErrorCode::NoError) {
        down();
        return error;
    }

    return attachProxy(std::move(proxy));
}

void XtunController::down()
{
    if (m_tunnel.handle && m_proxy) {
        libxtun_tunnel_detach_proxy(&m_tunnel, &m_proxy->handle);
    }
    m_proxy.reset();
    libxtun_tunnel_free(&m_tunnel);
}

ErrorCode XtunController::createProxy(const TunnelConfig &config, std::unique_ptr<Proxy> &proxy)
{
    const auto proto = proxyProto(static_cast<XtunProto>(config.proto()));
    if (!proto) {
        qWarning() << "XtunController::createProxy: xtun does not support protocol" << config.proto();
        return ErrorCode::NotImplementedError;
    }

    auto created = std::make_unique<Proxy>();
    created->controller = this;
    created->generation = m_proxyGeneration + 1;
    created->handle.loghandler = &XtunController::onLog;
    created->handle.statushandler = &XtunController::onStatus;
    created->handle.statushandler_priv = created.get();

    const std::vector<std::string> includeRoutes = toStdStrings(config.includeRoutes());
    const std::vector<std::string> excludeRoutes = toStdStrings(config.excludeRoutes());
    const std::vector<const char *> includeRoutesArgv = toArgv(includeRoutes);
    const std::vector<const char *> excludeRoutesArgv = toArgv(excludeRoutes);

    libxtun_proxy_opts proxyOpts {};
    proxyOpts.size = sizeof(proxyOpts);
    proxyOpts.includeRoutes = includeRoutesArgv.data();
    proxyOpts.excludeRoutes = excludeRoutesArgv.data();

    if (const int error = libxtun_proxy_new(&created->handle, *proto, config.config().toStdString().c_str(), &proxyOpts);
        error != LIBXTUN_OK) {
        qCritical() << "XtunController::createProxy: failed to create proxy:" << libxtun_strerror(error);
        return errorCode(error);
    }

    proxy = std::move(created);
    return ErrorCode::NoError;
}

ErrorCode XtunController::attachProxy(std::unique_ptr<Proxy> proxy)
{
    if (const int error = libxtun_tunnel_attach_proxy(&m_tunnel, &proxy->handle); error != LIBXTUN_OK) {
        qCritical() << "XtunController::attachProxy: failed to attach proxy:" << libxtun_strerror(error);
        down();
        return errorCode(error);
    }

    m_proxyGeneration = proxy->generation;
    if (m_proxy) {
        libxtun_tunnel_detach_proxy(&m_tunnel, &m_proxy->handle);
    }
    m_proxy = std::move(proxy);
    return ErrorCode::NoError;
}

void XtunController::onLog(const char *line, void *controller)
{
    Q_UNUSED(controller)
    qInfo().noquote() << "xtun:" << line;
}

void XtunController::onTunnelLog(int level, const char *line, void *controller)
{
    Q_UNUSED(controller)
    switch (level) {
    case LIBXTUN_LOG_ERROR: qCritical().noquote() << "xtun tunnel:" << line; break;
    case LIBXTUN_LOG_WARNING: qWarning().noquote() << "xtun tunnel:" << line; break;
    default: qInfo().noquote() << "xtun tunnel:" << line; break;
    }
}

void XtunController::onStatus(int status, void *proxy)
{
    const auto *source = static_cast<Proxy *>(proxy);
    XtunController *self = source->controller;
    const quint64 generation = source->generation;
    QMetaObject::invokeMethod(
            self,
            [self, generation, status]() {
                if (generation == self->m_proxyGeneration) {
                    emit self->statusChanged(tunnelStatus(status));
                }
            },
            Qt::QueuedConnection);
}

bool XtunController::setKillSwitchMode(KillSwitchMode mode)
{
    qWarning() << "XtunController::setKillSwitchMode: xtun cannot change killswitch mode at runtime yet, requested"
               << static_cast<int>(mode);
    return false;
}

bool XtunController::addKillSwitchAllowedRanges(const QStringList &ranges)
{
    qWarning()
            << "XtunController::addKillSwitchAllowedRanges: xtun does not support killswitch exceptions yet, requested"
            << ranges.size() << "ranges";
    return false;
}

bool XtunController::startLocalProxy(const QString &config)
{
    stopLocalProxy();

    auto localProxy = std::make_unique<Proxy>();
    localProxy->handle.loghandler = &XtunController::onLog;
    if (const int error =
                libxtun_proxy_new(&localProxy->handle, LIBXTUN_PROXY_PROTO_XRAY, config.toStdString().c_str(), nullptr);
        error != LIBXTUN_OK) {
        qCritical() << "XtunController::startLocalProxy: failed to create proxy:" << libxtun_strerror(error);
        return false;
    }

    m_localProxy = std::move(localProxy);
    return true;
}

bool XtunController::stopLocalProxy()
{
    m_localProxy.reset();
    return true;
}

bool XtunController::isLocalProxyRunning() const
{
    return m_localProxy != nullptr;
}
