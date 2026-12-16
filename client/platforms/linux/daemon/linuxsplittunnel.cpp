#include "linuxsplittunnel.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

#include <cstddef>
#include <cstring>
#include <fcntl.h>
#include <linux/bpf.h>
#include <linux/cn_proc.h>
#include <linux/connector.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "logger.h"
#include "platforms/linux/linuxdependencies.h"

namespace
{
    Logger logger("LinuxSplitTunnel");

    constexpr const char *kCgroupName = "amnvpn-excluded";
    constexpr const char *kTunnelInterface = "amn0";
    constexpr int kBypassTable = 3212;
    constexpr int kMainLookupPriority = 3210;
    constexpr int kBypassLookupPriority = 3211;
    const QStringList kIpFamilies { QStringLiteral("-4"), QStringLiteral("-6") };

    int bpf(int command, union bpf_attr *attr)
    {
        return static_cast<int>(syscall(__NR_bpf, command, attr, sizeof(*attr)));
    }

    int runIp(const QStringList &args)
    {
        QProcess process;
        process.start(QStringLiteral("ip"), args);
        process.waitForFinished();
        return process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    }

    QByteArray ipOutput(const QStringList &args)
    {
        QProcess process;
        process.start(QStringLiteral("ip"), args);
        process.waitForFinished();
        return process.readAllStandardOutput();
    }

    bool writeFile(const QString &path, const QByteArray &data)
    {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
            return false;
        }
        return file.flush();
    }

    bool isScript(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) && file.read(2) == "#!";
    }

    QStringList procCmdline(qint64 pid)
    {
        QFile file(QStringLiteral("/proc/%1/cmdline").arg(pid));
        if (!file.open(QIODevice::ReadOnly)) {
            return { };
        }
        QStringList args;
        for (const QByteArray &arg : file.readAll().split('\0')) {
            args.append(QString::fromLocal8Bit(arg));
        }
        return args;
    }

    qint64 parentPid(qint64 pid)
    {
        QFile file(QStringLiteral("/proc/%1/stat").arg(pid));
        if (!file.open(QIODevice::ReadOnly)) {
            return 0;
        }
        const QByteArray stat = file.readAll();
        const QList<QByteArray> fields = stat.mid(stat.lastIndexOf(')') + 2).split(' ');
        return fields.size() > 1 ? fields.at(1).toLongLong() : 0;
    }
}

LinuxSplitTunnel::LinuxSplitTunnel(QObject *parent) : QObject(parent)
{
    m_syncTimer.setSingleShot(true);
    m_syncTimer.setInterval(200);
    connect(&m_syncTimer, &QTimer::timeout, this, &LinuxSplitTunnel::syncBypassTable);
}

LinuxSplitTunnel::~LinuxSplitTunnel()
{
    stop();
}

bool LinuxSplitTunnel::start(const QStringList &appPaths)
{
    stop();

    for (const QString &path : appPaths) {
        const QString canonicalPath = QFileInfo(path).canonicalFilePath();
        const QString appPath = canonicalPath.isEmpty() ? path : canonicalPath;
        m_appPaths.insert(appPath);
        if (isScript(appPath)) {
            m_scriptPaths.insert(appPath);
        }
    }

    if (!createCgroup() || !attachSocketMarkProgram() || !openProcEvents() || !openRouteEvents()) {
        stop();
        return false;
    }

    removeRoutingRules();
    addRoutingRules();
    syncBypassTable();
    excludeRunningProcesses();

    logger.info() << "Split tunnel started for" << m_appPaths.size() << "apps";
    return true;
}

void LinuxSplitTunnel::stop()
{
    if (m_cgroupPath.isEmpty()) {
        return;
    }

    m_syncTimer.stop();
    closeEventSockets();
    removeRoutingRules();
    detachSocketMarkProgram();
    restoreExcludedProcesses();

    if (!QDir().rmdir(m_cgroupPath)) {
        logger.warning() << "Failed to remove cgroup" << m_cgroupPath;
    }

    m_cgroupPath.clear();
    m_appPaths.clear();
    m_scriptPaths.clear();
    m_originalCgroups.clear();
    logger.info() << "Split tunnel stopped";
}

bool LinuxSplitTunnel::createCgroup()
{
    m_cgroupRoot = LinuxDependencies::findCgroup2Path();
    if (m_cgroupRoot.isEmpty()) {
        logger.error() << "cgroup v2 is not mounted";
        return false;
    }

    m_cgroupPath = m_cgroupRoot + "/" + kCgroupName;
    if (!QDir().mkpath(m_cgroupPath)) {
        logger.error() << "Failed to create cgroup" << m_cgroupPath;
        return false;
    }
    return true;
}

bool LinuxSplitTunnel::attachSocketMarkProgram()
{
    struct bpf_insn program[] = {
        { BPF_ALU64 | BPF_MOV | BPF_K, BPF_REG_2, 0, 0, static_cast<__s32>(LinuxSplitTunnel::kExcludedSocketMark) },
        { BPF_STX | BPF_MEM | BPF_W, BPF_REG_1, BPF_REG_2, offsetof(struct bpf_sock, mark), 0 },
        { BPF_ALU64 | BPF_MOV | BPF_K, BPF_REG_0, 0, 0, 1 },
        { BPF_JMP | BPF_EXIT, 0, 0, 0, 0 },
    };

    union bpf_attr loadAttr;
    memset(&loadAttr, 0, sizeof(loadAttr));
    loadAttr.prog_type = BPF_PROG_TYPE_CGROUP_SOCK;
    loadAttr.expected_attach_type = BPF_CGROUP_INET_SOCK_CREATE;
    loadAttr.insns = reinterpret_cast<__u64>(program);
    loadAttr.insn_cnt = sizeof(program) / sizeof(program[0]);
    loadAttr.license = reinterpret_cast<__u64>("GPL");
    m_programFd = bpf(BPF_PROG_LOAD, &loadAttr);
    if (m_programFd < 0) {
        logger.error() << "Failed to load socket mark program:" << strerror(errno);
        return false;
    }

    const int cgroupFd = open(qPrintable(m_cgroupPath), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (cgroupFd < 0) {
        logger.error() << "Failed to open cgroup:" << strerror(errno);
        return false;
    }

    union bpf_attr attachAttr;
    memset(&attachAttr, 0, sizeof(attachAttr));
    attachAttr.target_fd = cgroupFd;
    attachAttr.attach_bpf_fd = m_programFd;
    attachAttr.attach_type = BPF_CGROUP_INET_SOCK_CREATE;
    const int result = bpf(BPF_PROG_ATTACH, &attachAttr);
    close(cgroupFd);
    if (result < 0) {
        logger.error() << "Failed to attach socket mark program:" << strerror(errno);
        return false;
    }
    return true;
}

void LinuxSplitTunnel::detachSocketMarkProgram()
{
    if (m_programFd < 0) {
        return;
    }

    const int cgroupFd = open(qPrintable(m_cgroupPath), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (cgroupFd >= 0) {
        union bpf_attr attr;
        memset(&attr, 0, sizeof(attr));
        attr.target_fd = cgroupFd;
        attr.attach_bpf_fd = m_programFd;
        attr.attach_type = BPF_CGROUP_INET_SOCK_CREATE;
        bpf(BPF_PROG_DETACH, &attr);
        close(cgroupFd);
    }
    close(m_programFd);
    m_programFd = -1;
}

bool LinuxSplitTunnel::openProcEvents()
{
    m_procSocket = socket(AF_NETLINK, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, NETLINK_CONNECTOR);
    if (m_procSocket < 0) {
        logger.error() << "Failed to open process events socket:" << strerror(errno);
        return false;
    }

    struct sockaddr_nl address;
    memset(&address, 0, sizeof(address));
    address.nl_family = AF_NETLINK;
    address.nl_groups = CN_IDX_PROC;
    if (bind(m_procSocket, reinterpret_cast<struct sockaddr *>(&address), sizeof(address)) < 0) {
        logger.error() << "Failed to bind process events socket:" << strerror(errno);
        return false;
    }

    struct __attribute__((aligned(NLMSG_ALIGNTO)))
    {
        struct nlmsghdr header;
        struct __attribute__((__packed__))
        {
            struct cn_msg message;
            enum proc_cn_mcast_op operation;
        } body;
    } request;
    memset(&request, 0, sizeof(request));
    request.header.nlmsg_len = sizeof(request);
    request.header.nlmsg_type = NLMSG_DONE;
    request.body.message.id.idx = CN_IDX_PROC;
    request.body.message.id.val = CN_VAL_PROC;
    request.body.message.len = sizeof(enum proc_cn_mcast_op);
    request.body.operation = PROC_CN_MCAST_LISTEN;
    if (send(m_procSocket, &request, sizeof(request), 0) < 0) {
        logger.error() << "Failed to subscribe to process events:" << strerror(errno);
        return false;
    }

    m_procNotifier = new QSocketNotifier(m_procSocket, QSocketNotifier::Read, this);
    connect(m_procNotifier, &QSocketNotifier::activated, this, &LinuxSplitTunnel::procEventsReady);
    return true;
}

bool LinuxSplitTunnel::openRouteEvents()
{
    m_routeSocket = socket(AF_NETLINK, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, NETLINK_ROUTE);
    if (m_routeSocket < 0) {
        logger.error() << "Failed to open route events socket:" << strerror(errno);
        return false;
    }

    struct sockaddr_nl address;
    memset(&address, 0, sizeof(address));
    address.nl_family = AF_NETLINK;
    address.nl_groups = RTMGRP_IPV4_ROUTE | RTMGRP_IPV6_ROUTE;
    if (bind(m_routeSocket, reinterpret_cast<struct sockaddr *>(&address), sizeof(address)) < 0) {
        logger.error() << "Failed to bind route events socket:" << strerror(errno);
        return false;
    }

    m_routeNotifier = new QSocketNotifier(m_routeSocket, QSocketNotifier::Read, this);
    connect(m_routeNotifier, &QSocketNotifier::activated, this, &LinuxSplitTunnel::routeEventsReady);
    return true;
}

void LinuxSplitTunnel::closeEventSockets()
{
    delete m_procNotifier;
    m_procNotifier = nullptr;
    delete m_routeNotifier;
    m_routeNotifier = nullptr;

    if (m_procSocket >= 0) {
        close(m_procSocket);
        m_procSocket = -1;
    }
    if (m_routeSocket >= 0) {
        close(m_routeSocket);
        m_routeSocket = -1;
    }
}

void LinuxSplitTunnel::procEventsReady()
{
    char buffer[4096] __attribute__((aligned(NLMSG_ALIGNTO)));
    ssize_t length;
    while ((length = recv(m_procSocket, buffer, sizeof(buffer), 0)) > 0) {
        for (struct nlmsghdr *message = reinterpret_cast<struct nlmsghdr *>(buffer); NLMSG_OK(message, length);
             message = NLMSG_NEXT(message, length)) {
            const struct cn_msg *connectorMessage = static_cast<const struct cn_msg *>(NLMSG_DATA(message));
            const struct proc_event *event = reinterpret_cast<const struct proc_event *>(connectorMessage->data);
            if (event->what == proc_event::PROC_EVENT_EXEC) {
                excludeIfMatches(event->event_data.exec.process_tgid);
            }
        }
    }
}

void LinuxSplitTunnel::routeEventsReady()
{
    char buffer[8192] __attribute__((aligned(NLMSG_ALIGNTO)));
    ssize_t length;
    while ((length = recv(m_routeSocket, buffer, sizeof(buffer), 0)) > 0) {
        for (struct nlmsghdr *message = reinterpret_cast<struct nlmsghdr *>(buffer); NLMSG_OK(message, length);
             message = NLMSG_NEXT(message, length)) {
            if (message->nlmsg_type != RTM_NEWROUTE && message->nlmsg_type != RTM_DELROUTE) {
                continue;
            }
            const struct rtmsg *route = static_cast<const struct rtmsg *>(NLMSG_DATA(message));
            if (route->rtm_table == RT_TABLE_MAIN && route->rtm_dst_len == 0) {
                m_syncTimer.start();
            }
        }
    }
}

void LinuxSplitTunnel::addRoutingRules()
{
    const QString mark = QString::number(kExcludedSocketMark);
    for (const QString &family : kIpFamilies) {
        runIp({ family, "rule", "add", "fwmark", mark, "lookup", "main", "suppress_prefixlength", "1", "pref",
                QString::number(kMainLookupPriority) });
        runIp({ family, "rule", "add", "fwmark", mark, "lookup", QString::number(kBypassTable), "pref",
                QString::number(kBypassLookupPriority) });
    }
}

void LinuxSplitTunnel::removeRoutingRules()
{
    for (const QString &family : kIpFamilies) {
        while (runIp({ family, "rule", "del", "pref", QString::number(kMainLookupPriority) }) == 0) {
        }
        while (runIp({ family, "rule", "del", "pref", QString::number(kBypassLookupPriority) }) == 0) {
        }
        runIp({ family, "route", "flush", "table", QString::number(kBypassTable) });
    }
}

void LinuxSplitTunnel::syncBypassTable()
{
    const QString table = QString::number(kBypassTable);
    for (const QString &family : kIpFamilies) {
        runIp({ family, "route", "flush", "table", table });

        const QJsonArray routes =
                QJsonDocument::fromJson(ipOutput({ "-j", family, "route", "show", "default", "table", "main" })).array();
        for (const QJsonValue &value : routes) {
            const QJsonObject route = value.toObject();
            const QString device = route.value("dev").toString();
            if (device.isEmpty() || device == kTunnelInterface) {
                continue;
            }

            QStringList args { family, "route", "add", "default" };
            if (route.contains("gateway")) {
                args << "via" << route.value("gateway").toString();
            }
            args << "dev" << device;
            if (route.contains("prefsrc")) {
                args << "src" << route.value("prefsrc").toString();
            }
            if (route.contains("metric")) {
                args << "metric" << QString::number(route.value("metric").toInt());
            }
            args << "table" << table;
            runIp(args);
        }
    }
}

void LinuxSplitTunnel::excludeRunningProcesses()
{
    const QStringList entries = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        bool isPid = false;
        const qint64 pid = entry.toLongLong(&isPid);
        if (isPid) {
            excludeIfMatches(pid);
        }
    }
}

void LinuxSplitTunnel::excludeIfMatches(qint64 pid)
{
    if (isExcludedApp(pid)) {
        moveToExcludedCgroup(pid);
    }
}

bool LinuxSplitTunnel::isExcludedApp(qint64 pid) const
{
    const QString executable = QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid)).canonicalFilePath();
    if (m_appPaths.contains(executable)) {
        return true;
    }

    const QStringList args = procCmdline(pid);
    if (args.size() < 2 || !QFileInfo(args.at(1)).isAbsolute()) {
        return false;
    }
    return m_scriptPaths.contains(QFileInfo(args.at(1)).canonicalFilePath());
}

void LinuxSplitTunnel::moveToExcludedCgroup(qint64 pid)
{
    const QString original = originalCgroup(pid);
    if (original.isEmpty() || m_cgroupRoot + original == m_cgroupPath) {
        return;
    }

    if (!writeFile(m_cgroupPath + "/cgroup.procs", QByteArray::number(pid))) {
        logger.warning() << "Failed to exclude process" << pid;
        return;
    }
    m_originalCgroups.insert(pid, original);
    logger.debug() << "Excluded process" << pid << "from the VPN";
}

QString LinuxSplitTunnel::originalCgroup(qint64 pid) const
{
    QFile file(QStringLiteral("/proc/%1/cgroup").arg(pid));
    if (!file.open(QIODevice::ReadOnly)) {
        return { };
    }
    for (const QByteArray &line : file.readAll().split('\n')) {
        if (line.startsWith("0::")) {
            return QString::fromUtf8(line.mid(3));
        }
    }
    return { };
}

void LinuxSplitTunnel::restoreExcludedProcesses()
{
    QFile procs(m_cgroupPath + "/cgroup.procs");
    if (!procs.open(QIODevice::ReadOnly)) {
        return;
    }

    for (const QByteArray &line : procs.readAll().split('\n')) {
        const qint64 pid = line.toLongLong();
        if (pid <= 0) {
            continue;
        }

        qint64 ancestor = pid;
        while (ancestor > 1 && !m_originalCgroups.contains(ancestor)) {
            ancestor = parentPid(ancestor);
        }
        const QString target = m_originalCgroups.value(ancestor);

        if (target.isEmpty() || !writeFile(m_cgroupRoot + target + "/cgroup.procs", QByteArray::number(pid))) {
            writeFile(m_cgroupRoot + "/cgroup.procs", QByteArray::number(pid));
        }
    }
}
