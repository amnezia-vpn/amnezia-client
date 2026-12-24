/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "linuxnetworkwatcherworker.h"

#include <QtDBus/QtDBus>

#include "leakdetector.h"
#include "logger.h"
#include <QFile>
#include <QNetworkInterface>
#include <QTimer>
#include <cerrno>
#include <cstring>
#include <linux/if_addr.h>
#include <linux/ipv6_route.h>
#include <linux/rtnetlink.h>
#include <poll.h>
#include <sys/socket.h>
#include <utility>

namespace
{
    QDBusUnixFileDescriptor openRouteMonitor()
    {
        QDBusUnixFileDescriptor monitor;
        monitor.giveFileDescriptor(socket(AF_NETLINK, SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC, NETLINK_ROUTE));
        if (!monitor.isValid())
            return { };

        sockaddr_nl address { };
        address.nl_family = AF_NETLINK;
        address.nl_groups = RTMGRP_IPV4_ROUTE | RTMGRP_IPV6_ROUTE | RTMGRP_IPV4_RULE | (1u << (RTNLGRP_IPV6_RULE - 1));
        const int group = RTNLGRP_NEXTHOP;
        const int fd = monitor.fileDescriptor();
        if (bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0
            || setsockopt(fd, SOL_NETLINK, NETLINK_ADD_MEMBERSHIP, &group, sizeof(group)) != 0)
            return { };
        return monitor;
    }

    bool matchMetricChange(const nlmsghdr *message, bool increasing, QMap<QByteArray, QPair<int, quint32>> &pending,
                           QList<qint64> &metrics)
    {
        if ((message->nlmsg_type != RTM_NEWROUTE && message->nlmsg_type != RTM_DELROUTE)
            || message->nlmsg_len < NLMSG_LENGTH(sizeof(rtmsg)))
            return false;
        const auto *route = static_cast<const rtmsg *>(NLMSG_DATA(message));
        if (route->rtm_table != RT_TABLE_MAIN || route->rtm_family != AF_INET || route->rtm_dst_len != 0)
            return false;

        QByteArray key(reinterpret_cast<const char *>(route), sizeof(rtmsg));
        quint32 metric = 0;
        int remaining = RTM_PAYLOAD(message);
        for (auto *attr = RTM_RTA(route); RTA_OK(attr, remaining); attr = RTA_NEXT(attr, remaining)) {
            if (attr->rta_type == RTA_PRIORITY) {
                if (RTA_PAYLOAD(attr) != sizeof(metric))
                    return false;
                std::memcpy(&metric, RTA_DATA(attr), sizeof(metric));
            } else {
                key.append(reinterpret_cast<const char *>(attr), attr->rta_len);
            }
        }
        if (remaining != 0)
            return false;

        auto it = pending.find(key);
        if (it == pending.end()) {
            if (message->nlmsg_type == RTM_DELROUTE && (metrics.size() <= 1 || metric == metrics.first()))
                return false;
            if (metrics.size() > 1 && !pending.isEmpty())
                return false;
            pending.insert(key, { message->nlmsg_type, metric });
            return true;
        }
        const qint64 delta =
                message->nlmsg_type == RTM_NEWROUTE ? qint64(metric) - it->second : qint64(it->second) - metric;
        if (it->first == message->nlmsg_type || delta != (increasing ? 20000 : -20000))
            return false;
        if (metrics.size() > 1) {
            const bool addedFirst = it->first == RTM_NEWROUTE;
            const auto index = metrics.indexOf(addedFirst ? metric : it->second);
            const auto replacement = addedFirst ? it->second : metric;
            if (index < 0 || (index > 0 && metrics[index - 1] >= replacement)
                || (index + 1 < metrics.size() && replacement >= metrics[index + 1]))
                return false;
            metrics[index] = replacement;
        }
        pending.erase(it);
        return true;
    }

    // The kernel can finish assigning the tunnel's own link-local address
    // after tunnelConnected(). Never exempt deletions or underlay routes.
    bool initialTunnelRoute(const nlmsghdr *message, bool &allowAddress, bool &allowPrefix, QByteArray &tentativeUla)
    {
        if (message->nlmsg_type != RTM_NEWROUTE || message->nlmsg_len < NLMSG_LENGTH(sizeof(rtmsg)))
            return false;
        const auto *route = static_cast<const rtmsg *>(NLMSG_DATA(message));
        const bool local = route->rtm_table == RT_TABLE_LOCAL && route->rtm_type == RTN_LOCAL && route->rtm_dst_len == 128;
        const bool prefix = route->rtm_table == RT_TABLE_MAIN && route->rtm_type == RTN_UNICAST && route->rtm_dst_len == 64;
        if ((!local && !prefix) || route->rtm_family != AF_INET6 || route->rtm_protocol != RTPROT_KERNEL || route->rtm_src_len)
            return false;

        bool &allowed = local ? allowAddress : allowPrefix;
        if (!allowed && (!local || tentativeUla.isEmpty()))
            return false;
        quint32 priority = 0;
        int index = 0;
        const void *destination = nullptr;
        int remaining = RTM_PAYLOAD(message);
        for (auto *attr = RTM_RTA(route); RTA_OK(attr, remaining); attr = RTA_NEXT(attr, remaining)) {
            if (attr->rta_type == RTA_OIF && RTA_PAYLOAD(attr) == sizeof(index))
                std::memcpy(&index, RTA_DATA(attr), sizeof(index));
            else if (attr->rta_type == RTA_DST && RTA_PAYLOAD(attr) == 16)
                destination = RTA_DATA(attr);
            else if (attr->rta_type == RTA_TABLE) {
                quint32 table = 0;
                if (RTA_PAYLOAD(attr) != sizeof(table))
                    return false;
                std::memcpy(&table, RTA_DATA(attr), sizeof(table));
                if (table != route->rtm_table)
                    return false;
            } else if (attr->rta_type == RTA_PRIORITY && RTA_PAYLOAD(attr) == sizeof(priority)) {
                std::memcpy(&priority, RTA_DATA(attr), sizeof(priority));
            } else if (attr->rta_type != RTA_CACHEINFO
                     && attr->rta_type != RTA_PREF)
                return false;
        }
        if (remaining || !destination || index <= 0 || priority != (local ? 0u : 256u)
            || index != QNetworkInterface::interfaceIndexFromName(QStringLiteral("amn0")))
            return false;
        if (local && tentativeUla.size() == 16 && std::memcmp(destination, tentativeUla.constData(), 16) == 0) {
            tentativeUla.clear();
            return true;
        }
        if (!allowed || std::memcmp(destination, "\xfe\x80\0\0\0\0\0\0", 8) != 0)
            return false;
        allowed = false;
        return true;
    }

    QByteArray readNetworkFile(const QString &path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return { };
        return file.readAll();
    }

    QByteArray tentativeTunnelUla()
    {
        const auto addresses = readNetworkFile(QStringLiteral("/proc/net/if_inet6"));
        for (const auto &row : addresses.split('\n')) {
            const auto fields = row.simplified().split(' ');
            if (fields.size() != 6 || fields[5] != "amn0" || fields[2] != "40"
                || !(fields[0].startsWith("fc") || fields[0].startsWith("fd")))
                continue;
            const auto flags = fields[4].toUInt(nullptr, 16);
            if ((flags & (IFA_F_TENTATIVE | IFA_F_DADFAILED)) == IFA_F_TENTATIVE)
                return QByteArray::fromHex(fields[0]);
        }
        return { };
    }

    qsizetype localRouteIndex(const QStringList &snapshot, const QByteArray &address)
    {
        if (address.isEmpty())
            return -1;
        const auto prefix = QString::fromLatin1(address.toHex()) + QStringLiteral(" 80 ");
        for (qsizetype i = 0; i < snapshot.size(); ++i) {
            if (snapshot[i].startsWith(prefix) && snapshot[i].endsWith(QStringLiteral(" amn0"))
                // Match the zero priority required by initialTunnelRoute.
                // A different table can contain another local /128.
                && snapshot[i].section(' ', 5, 5) == QStringLiteral("00000000")
                && (snapshot[i].section(' ', -2, -2).toUInt(nullptr, 16) & RTF_LOCAL))
                return i;
        }
        return -1;
    }

    bool tunnelLinkLocalRow(const QByteArrayList &fields)
    {
        return fields.size() == 10 && fields[9] == "amn0" && fields[0].startsWith("fe80000000000000")
                && (fields[1] == "40" || fields[1] == "80");
    }

    QStringList interfaceSnapshot()
    {
        QStringList result;
        bool tunnel = false;
        for (const auto &device : QNetworkInterface::allInterfaces()) {
            if (!device.flags().testFlag(QNetworkInterface::IsRunning))
                continue;
            if (device.type() == QNetworkInterface::Wifi)
                return { };
            const auto entries = device.addressEntries();
            if (device.name() == QStringLiteral("amn0") && !entries.isEmpty()) {
                tunnel = true;
                result.append(device.name() + ':' + QString::number(device.index()));
            }
            for (const auto &entry : entries) {
                if (device.name() == QStringLiteral("amn0") && entry.prefixLength() == 64
                    && entry.ip().protocol() == QAbstractSocket::IPv6Protocol && entry.ip().isLinkLocal())
                    continue;
                result.append(device.name() + ':' + QString::number(device.index()) + ':' + entry.ip().toString() + '/'
                              + QString::number(entry.prefixLength()));
            }
        }
        result.sort();
        if (!tunnel)
            return { };

        const auto ipv4 = readNetworkFile(QStringLiteral("/proc/net/route"));
        const auto ipv6 = readNetworkFile(QStringLiteral("/proc/net/ipv6_route"));
        if (ipv4.isEmpty() || ipv6.isEmpty())
            return { };

        qint64 lastMetric = -1;
        for (const auto &row : ipv4.split('\n')) {
            if (row.isEmpty() || row.startsWith("Iface"))
                continue;
            auto fields = row.simplified().split(' ');
            if (fields.size() != 11)
                return { };
            if (fields[1] == "00000000" && fields[7] == "00000000") {
                bool ok = false;
                const auto metric = fields[6].toLongLong(&ok);
                if (!ok || metric <= lastMetric)
                    return { };
                lastMetric = metric;
            }
            result.append(QString::fromLatin1(QByteArrayList(fields).join(' ')));
        }
        for (const auto &row : ipv6.split('\n')) {
            if (row.isEmpty())
                continue;
            auto fields = row.simplified().split(' ');
            if (fields.size() != 10)
                return { };
            if (tunnelLinkLocalRow(fields))
                continue;
            fields.remove(6, 2);
            result.append(QString::fromLatin1(QByteArrayList(fields).join(' ')));
        }
        return lastMetric >= 0 ? result : QStringList { };
    }

    bool isDefault(const QStringList &fields)
    {
        return fields.size() == 11 && fields[1] == "00000000" && fields[7] == "00000000";
    }

    // Only the single-default case permits a replacement alongside the
    // original. Multiple defaults must retain their relative order.
    int metricChanges(const QStringList &sample, const QStringList &original, bool singleDefault)
    {
        if (sample == original)
            return 0;
        int changed = 0;
        const bool overlap = singleDefault && sample.size() == original.size() + 1;
        if (!overlap && sample.size() != original.size())
            return -1;
        auto expected = original;
        for (qsizetype i = 0; i < original.size(); ++i) {
            if (!overlap && sample[i] == original[i])
                continue;
            auto fields = original[i].split(' ');
            if (!isDefault(fields))
                continue;
            fields[6] = QString::number(fields[6].toLongLong() + 20000);
            ++changed;
            if (overlap)
                expected.insert(i + 1, fields.join(' '));
            else
                expected[i] = fields.join(' ');
        }
        return sample == expected ? changed : -1;
    }

    qint64 packetCount(const QString &counter)
    {
        bool ok = false;
        const auto value =
                readNetworkFile(QStringLiteral("/sys/class/net/amn0/statistics/") + counter).trimmed().toLongLong(&ok);
        return ok ? value : -1;
    }
}

// https://developer.gnome.org/NetworkManager/stable/nm-dbus-types.html#NMDeviceType
#ifndef NM_DEVICE_TYPE_WIFI
#  define NM_DEVICE_TYPE_WIFI 2
#endif

// https://developer.gnome.org/NetworkManager/stable/nm-dbus-types.html#NM80211ApFlags
// Wifi network has no security
#ifndef NM_802_11_AP_SEC_NONE
#  define NM_802_11_AP_SEC_NONE 0x00000000
#endif

// Wifi network has WEP (40 bits)
#ifndef NM_802_11_AP_SEC_PAIR_WEP40
#  define NM_802_11_AP_SEC_PAIR_WEP40 0x00000001
#endif

// Wifi network has WEP (104 bits)
#ifndef NM_802_11_AP_SEC_PAIR_WEP104
#  define NM_802_11_AP_SEC_PAIR_WEP104 0x00000002
#endif

#define NM_802_11_AP_SEC_WEAK_CRYPTO \
  (NM_802_11_AP_SEC_PAIR_WEP40 | NM_802_11_AP_SEC_PAIR_WEP104)


enum NMState {
    NM_STATE_UNKNOWN = 0,
    NM_STATE_ASLEEP = 10,
    NM_STATE_DISABLED = 10,
    NM_STATE_DISCONNECTED = 20,
    NM_STATE_DISCONNECTING = 30,
    NM_STATE_CONNECTING = 40,
    NM_STATE_CONNECTED_LOCAL = 50,
    NM_STATE_CONNECTED_SITE = 60,
    NM_STATE_CONNECTED_GLOBAL = 70
};


constexpr const char* DBUS_NETWORKMANAGER = "org.freedesktop.NetworkManager";
constexpr const char* DBUS_NETWORKMANAGER_PATH = "/org/freedesktop/NetworkManager";

namespace {
Logger logger("LinuxNetworkWatcherWorker");
}

static inline bool checkUnsecureFlags(int rsnFlags, int wpaFlags) {
  // If neither WPA nor WPA2/RSN are supported, then the network is unencrypted
  if (rsnFlags == NM_802_11_AP_SEC_NONE && wpaFlags == NM_802_11_AP_SEC_NONE) {
    return false;
  }

  // Consider the user of weak cryptography to be unsecure
  if ((rsnFlags & NM_802_11_AP_SEC_WEAK_CRYPTO) ||
      (wpaFlags & NM_802_11_AP_SEC_WEAK_CRYPTO)) {
    return false;
  }
  // Otherwise, the network is secured with reasonable cryptography
  return true;
}

LinuxNetworkWatcherWorker::LinuxNetworkWatcherWorker(QThread* thread) {
  MZ_COUNT_CTOR(LinuxNetworkWatcherWorker);
  moveToThread(thread);
}

LinuxNetworkWatcherWorker::~LinuxNetworkWatcherWorker() {
  MZ_COUNT_DTOR(LinuxNetworkWatcherWorker);
}

void LinuxNetworkWatcherWorker::initialize() {
  logger.debug() << "initialize";

  logger.debug()
      << "Retrieving the list of wifi network devices from NetworkManager";

  // To know the NeworkManager DBus methods and properties, read the official
  // documentation:
  // https://developer.gnome.org/NetworkManager/stable/gdbus-org.freedesktop.NetworkManager.html

  QDBusInterface nm(DBUS_NETWORKMANAGER, DBUS_NETWORKMANAGER_PATH,
                    DBUS_NETWORKMANAGER, QDBusConnection::systemBus());
  if (!nm.isValid()) {
    logger.error()
        << "Failed to connect to the network manager via system dbus";
    return;
  }

  QDBusMessage msg = nm.call("GetDevices");
  QDBusArgument arg = msg.arguments().at(0).value<QDBusArgument>();
  if (arg.currentType() != QDBusArgument::ArrayType) {
    logger.error() << "Expected an array of devices";
    return;
  }

  QList<QDBusObjectPath> paths = qdbus_cast<QList<QDBusObjectPath> >(arg);
  for (const QDBusObjectPath& path : paths) {
    QString devicePath = path.path();
    QDBusInterface device(DBUS_NETWORKMANAGER, devicePath,
                          "org.freedesktop.NetworkManager.Device",
                          QDBusConnection::systemBus());
    if (device.property("DeviceType").toInt() != NM_DEVICE_TYPE_WIFI) {
      continue;
    }

    logger.debug() << "Found a wifi device:" << devicePath;
    m_devicePaths.append(devicePath);

    // Here we monitor the changes.
    QDBusConnection::systemBus().connect(
        DBUS_NETWORKMANAGER, devicePath, "org.freedesktop.DBus.Properties",
        "PropertiesChanged", this,
        SLOT(propertyChanged(QString, QVariantMap, QStringList)));
  }

  QDBusConnection::systemBus().connect(DBUS_NETWORKMANAGER,
                                       DBUS_NETWORKMANAGER_PATH,
                                       DBUS_NETWORKMANAGER,
                                       "StateChanged",
                                       this, SLOT(NMStateChanged(quint32)));
  m_previousState = nm.property("State").toUInt();
  if (m_previousState == NM_STATE_CONNECTED_GLOBAL)
      rememberGlobalPath();

  if (m_devicePaths.isEmpty()) {
    logger.warning() << "No wifi devices found";
    return;
  }

  // We could be already be activated.
  checkDevices();
}

void LinuxNetworkWatcherWorker::propertyChanged(QString interface,
                                                QVariantMap properties,
                                                QStringList list) {
  Q_UNUSED(list);

  logger.debug() << "Properties changed for interface" << interface;

  if (!properties.contains("ActiveAccessPoint")) {
    logger.debug() << "Access point did not changed. Ignoring the changes";
    return;
  }

  checkDevices();
}

void LinuxNetworkWatcherWorker::checkDevices() {
  logger.debug() << "Checking devices";

  for (const QString& devicePath : m_devicePaths) {
    QDBusInterface wifiDevice(DBUS_NETWORKMANAGER, devicePath,
                              "org.freedesktop.NetworkManager.Device.Wireless",
                              QDBusConnection::systemBus());

    // Check the access point path
    QString accessPointPath = wifiDevice.property("ActiveAccessPoint")
                                  .value<QDBusObjectPath>()
                                  .path();
    if (accessPointPath.isEmpty()) {
      logger.warning() << "No access point found";
      continue;
    }

    QDBusInterface ap(DBUS_NETWORKMANAGER, accessPointPath,
                      "org.freedesktop.NetworkManager.AccessPoint",
                      QDBusConnection::systemBus());

    QVariant rsnFlags = ap.property("RsnFlags");
    QVariant wpaFlags = ap.property("WpaFlags");
    if (!rsnFlags.isValid() || !wpaFlags.isValid()) {
      // We are probably not connected.
      continue;
    }

    if (!checkUnsecureFlags(rsnFlags.toInt(), wpaFlags.toInt())) {
      QString ssid = ap.property("Ssid").toString();
      QString bssid = ap.property("HwAddress").toString();

      // We have found 1 unsecured network. We don't need to check other wifi
      // network devices.
      logger.warning() << "Unsecured AP detected!"
                       << "rsnFlags:" << rsnFlags.toInt()
                       << "wpaFlags:" << wpaFlags.toInt()
                       << "ssid:" << logger.sensitive(ssid);
      emit unsecuredNetwork(ssid, bssid);
      break;
    }

  }
}

bool LinuxNetworkWatcherWorker::MetricCycle::readChanges(const QDBusUnixFileDescriptor &monitor, bool newSite, bool expectLocal)
{
    if (!monitor.isValid())
        return false;
    // A second SITE may supersede the timer. Finish the preceding
    // return pair first, without attributing it to the new cycle.
    // Metric events queued during the initial snapshot belong to the
    // first SITE. Only a subsequent SITE can interrupt a return pair.
    bool finishing = newSite && std::exchange(siteSeen, true) && events != 0;
    if (finishing && events == 2 * increaseEvents && pending.isEmpty()) {
        events = 0;
        finishing = false;
    }
    const int fd = monitor.fileDescriptor();
    alignas(nlmsghdr) char buffer[8192];
    for (int i = 0; i < 64; ++i) {
        auto size = recv(fd, buffer, sizeof(buffer), MSG_TRUNC);
        if (size < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK)
                return false;
            // The route can be visible in procfs just before the netlink
            // notification arrives. Wait at most once for this local /128.
            if (expectLocal && !tentativeUla.isEmpty()) {
                expectLocal = false;
                pollfd descriptor { fd, POLLIN, 0 };
                const int ready = poll(&descriptor, 1, 1);
                if (ready < 0 || (ready && descriptor.revents != POLLIN))
                    return false;
                if (ready)
                    continue;
            }
            return !finishing;
        }
        if (size == 0 || size > ssize_t(sizeof(buffer)))
            return false;
        auto *message = reinterpret_cast<nlmsghdr *>(buffer);
        for (; NLMSG_OK(message, size); message = NLMSG_NEXT(message, size)) {
            if (initialTunnelRoute(message, allowLocalAddress, allowLocalPrefix, tentativeUla))
                continue;
            if (++events > 2 * increaseEvents || !matchMetricChange(message, events <= increaseEvents, pending, metrics)
                || (events == increaseEvents && !pending.isEmpty()))
                return false;
            if (finishing && events == 2 * increaseEvents && pending.isEmpty()) {
                events = 0;
                finishing = false;
            }
        }
        if (size != 0)
            return false;
    }
    return false;
}

void LinuxNetworkWatcherWorker::tunnelConnected()
{
    if (m_previousState == NM_STATE_CONNECTED_GLOBAL) {
        ++m_generation;
        rememberGlobalPath(true);
    }
}

void LinuxNetworkWatcherWorker::rememberGlobalPath(bool connected)
{
    m_cycle = { };
    // Record a tentative address before subscribing. DAD can complete
    // immediately after bind, before the first snapshot.
    if (connected) {
        const auto ipv6 = readNetworkFile(QStringLiteral("/proc/net/ipv6_route"));
        m_cycle.allowLocalAddress = m_cycle.allowLocalPrefix = !ipv6.isEmpty();
        for (const auto &row : ipv6.split('\n')) {
            const auto fields = row.simplified().split(' ');
            if (!tunnelLinkLocalRow(fields))
                continue;
            m_cycle.allowLocalPrefix = false;
            if (fields[1] == "80")
                m_cycle.allowLocalAddress = false;
        }
        m_cycle.tentativeUla = tentativeTunnelUla();
    }
    m_routeMonitor = openRouteMonitor();
    m_globalInterfaces = interfaceSnapshot();
    m_defaultMetrics.clear();
    for (const auto &row : m_globalInterfaces) {
        const auto fields = row.split(' ');
        if (isDefault(fields))
            m_defaultMetrics.append(fields[6].toLongLong());
    }
    if (localRouteIndex(m_globalInterfaces, m_cycle.tentativeUla) >= 0) {
        // The route may have arrived before bind. Consume any queued
        // notification now and never exempt a later replacement.
        if (!m_cycle.readChanges(m_routeMonitor, false, true)
            || (m_cycle.events && m_defaultMetrics.size() != 1))
            m_routeMonitor = { };
        m_cycle.tentativeUla.clear();
    }
}

void LinuxNetworkWatcherWorker::NMStateChanged(quint32 state)
{
    logger.debug() << "NMStateChanged " << state;

    const auto generation = ++m_generation;
    const auto previous = std::exchange(m_previousState, state);
    const auto before = std::exchange(m_siteInterfaces, QStringList { });
    if (state == NM_STATE_CONNECTED_SITE && previous == NM_STATE_CONNECTED_GLOBAL) {
        auto site = interfaceSnapshot();
        auto baseline = m_globalInterfaces;
        const auto address = m_cycle.tentativeUla;
        const auto index = localRouteIndex(site, address);
        if (index >= 0) {
            // IPv6 rows follow all IPv4 rows. Count from the end because
            // the old and new IPv4 defaults can coexist during replacement.
            const auto position = baseline.size() - (site.size() - index - 1);
            if (position < 0) {
                m_cycle.tentativeUla.clear();
                return;
            }
            baseline.insert(position, site[index]);
        }
        const int changed = metricChanges(site, baseline, m_defaultMetrics.size() == 1);
        if (changed < 0) {
            m_cycle.tentativeUla.clear();
            return;
        }
        if (m_defaultMetrics.size() > 1) {
            m_cycle.metrics = m_defaultMetrics;
            m_cycle.increaseEvents = 2 * changed;
        }
        const bool valid = m_cycle.readChanges(m_routeMonitor, true, index >= 0);
        const bool notified = !address.isEmpty() && m_cycle.tentativeUla.isEmpty();
        m_cycle.tentativeUla.clear();
        if (!valid || (index >= 0 && !notified)
            || (m_defaultMetrics.size() == 1 ? m_cycle.events > 2 : m_cycle.events != m_cycle.increaseEvents))
            return;
        if (notified && index < 0) {
            // DAD finished between the SITE snapshot and recv. A complete
            // metric replacement may have finished in the same interval.
            auto refreshed = interfaceSnapshot();
            const auto row = localRouteIndex(refreshed, address);
            if (row < 0)
                return;
            const auto route = refreshed.takeAt(row);
            const auto position = baseline.size() - (refreshed.size() - row);
            if (position < 0)
                return;
            if (refreshed != site) {
                // The first validated snapshot may still contain both
                // defaults. The second must show the completed replacement.
                const bool overlap = changed == 1 && site.size() == baseline.size() + 1;
                if (m_defaultMetrics.size() != 1 || m_cycle.events != 2 || (site != baseline && !overlap)
                    || refreshed.size() != baseline.size() || metricChanges(refreshed, baseline, true) != 1)
                    return;
            }
            baseline.insert(position, route);
            refreshed.insert(row, route);
            site = std::move(refreshed);
        }
        m_globalInterfaces = baseline;
        m_siteInterfaces = site;
    } else if (state == NM_STATE_ASLEEP || state == NM_STATE_DISABLED) {
        emit wakeup();
    } else if (state == NM_STATE_CONNECTED_GLOBAL) {
        const auto original = m_globalInterfaces;
        const auto current = interfaceSnapshot();
        const bool single = m_defaultMetrics.size() == 1;
        if (before.isEmpty() || (single ? metricChanges(current, original, true) < 0 : current != original)
            || !m_cycle.readChanges(m_routeMonitor)
            || (!m_cycle.events && (before != original || current != original))
            || (!single && (m_cycle.events != 2 * m_cycle.increaseEvents || !m_cycle.pending.isEmpty()
                            || m_cycle.metrics != m_defaultMetrics))) {
            rememberGlobalPath();
            emit networkChanged();
            return;
        }

        if (!single) {
            m_cycle.events = 0;
            m_cycle.increaseEvents = 0;
        }

        const auto rx = packetCount(QStringLiteral("rx_packets"));
        const auto tx = packetCount(QStringLiteral("tx_packets"));
        if (rx < 0 || tx < 0) {
            rememberGlobalPath();
            emit networkChanged();
            return;
        }

        QTimer::singleShot(1000, this, [this, generation, original, rx, tx]() {
            if (generation != m_generation)
                return;
            // Keep the same subscription across both notifications and the
            // grace period. A new metric cycle during the timer is unrelated.
            const int expected = m_cycle.events ? 4 : 0;
            if (original != interfaceSnapshot() || !m_cycle.readChanges(m_routeMonitor)
                || m_cycle.events != expected || !m_cycle.pending.isEmpty()
                || packetCount(QStringLiteral("rx_packets")) <= rx || packetCount(QStringLiteral("tx_packets")) <= tx) {
                rememberGlobalPath();
                emit networkChanged();
                return;
            }
            m_cycle = { };
        });
    }
}
