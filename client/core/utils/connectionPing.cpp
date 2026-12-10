#include "connectionPing.h"

#include <QHostAddress>
#include <QScopeGuard>
#include <QtEndian>

#include <cstring>

#ifdef Q_OS_WIN
    #include <QNetworkInterface>

    #include <winsock2.h>
    #include <ws2ipdef.h>

    #include <iphlpapi.h>
    #include <winternl.h>

    #include <icmpapi.h>
#else
    #include <QDeadlineTimer>
    #include <QElapsedTimer>
    #include <QRandomGenerator>

    #include <cerrno>
    #include <fcntl.h>
    #include <netdb.h>
    #include <netinet/icmp6.h>
    #include <netinet/ip_icmp.h>
    #include <poll.h>
    #include <sys/socket.h>
    #include <unistd.h>
#endif

namespace
{
    constexpr int pingTimeoutMs = 2000;

#ifdef Q_OS_WIN
    int measureEcho(const QHostAddress &address, bool ipv6)
    {
        const HANDLE handle = ipv6 ? Icmp6CreateFile() : IcmpCreateFile();
        if (handle == INVALID_HANDLE_VALUE) {
            return -1;
        }
        const auto closeHandle = qScopeGuard([handle] { IcmpCloseHandle(handle); });

        char payload = 0;
        constexpr auto replyDataSize = sizeof(payload) + 8 + sizeof(IO_STATUS_BLOCK);
        if (ipv6) {
            sockaddr_in6 source {};
            source.sin6_family = AF_INET6;
            sockaddr_in6 destination {};
            destination.sin6_family = AF_INET6;
            destination.sin6_scope_id = QNetworkInterface::interfaceIndexFromName(address.scopeId());
            const auto ipv6Address = address.toIPv6Address();
            std::memcpy(&destination.sin6_addr, ipv6Address.c, sizeof(ipv6Address.c));

            struct
            {
                ICMPV6_ECHO_REPLY header;
                char data[replyDataSize];
            } reply {};
            const auto count = Icmp6SendEcho2(handle, nullptr, nullptr, nullptr, &source, &destination, &payload,
                                              sizeof(payload), nullptr, &reply, sizeof(reply), pingTimeoutMs);
            return count && reply.header.Status == IP_SUCCESS ? static_cast<int>(reply.header.RoundTripTime) : -1;
        }

        struct
        {
            ICMP_ECHO_REPLY header;
            char data[replyDataSize];
        } reply {};
        const auto count = IcmpSendEcho(handle, qToBigEndian(address.toIPv4Address()), &payload, sizeof(payload),
                                        nullptr, &reply, sizeof(reply), pingTimeoutMs);
        return count && reply.header.Status == IP_SUCCESS ? static_cast<int>(reply.header.RoundTripTime) : -1;
    }
#else
    struct EchoHeader
    {
        quint8 type;
        quint8 code;
        quint16 checksum;
        quint16 identifier;
        quint16 sequence;
    };
    static_assert(sizeof(EchoHeader) == 8);

    int measureEcho(const QHostAddress &address, bool ipv6)
    {
        addrinfo hints {};
        hints.ai_family = ipv6 ? AF_INET6 : AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        hints.ai_flags = AI_NUMERICHOST;
        addrinfo *destination = nullptr;
        if (getaddrinfo(address.toString().toLatin1().constData(), nullptr, &hints, &destination) != 0) {
            return -1;
        }
        const auto freeDestination = qScopeGuard([destination] { freeaddrinfo(destination); });

        int socketType = SOCK_DGRAM;
    #ifdef SOCK_CLOEXEC
        socketType |= SOCK_CLOEXEC;
    #endif
        const int fd = socket(hints.ai_family, socketType, ipv6 ? IPPROTO_ICMPV6 : IPPROTO_ICMP);
        if (fd < 0) {
            return -1;
        }
        const auto closeSocket = qScopeGuard([fd] { close(fd); });
    #ifndef SOCK_CLOEXEC
        if (fcntl(fd, F_SETFD, FD_CLOEXEC) == -1) {
            return -1;
        }
    #endif
        if (::connect(fd, destination->ai_addr, destination->ai_addrlen) != 0) {
            return -1;
        }

        const auto random = QRandomGenerator::global()->generate();
        const auto identifier = static_cast<quint16>(random >> 16);
        const auto sequence = static_cast<quint16>(random);
        EchoHeader request { static_cast<quint8>(ipv6 ? ICMP6_ECHO_REQUEST : ICMP_ECHO), 0, 0, qToBigEndian(identifier),
                             qToBigEndian(sequence) };
        if (!ipv6) {
            quint32 sum = (request.type << 8) + identifier + sequence;
            sum = (sum & 0xffff) + (sum >> 16);
            sum = (sum & 0xffff) + (sum >> 16);
            request.checksum = qToBigEndian(static_cast<quint16>(~sum));
        }

        QElapsedTimer elapsed;
        elapsed.start();
        if (send(fd, &request, sizeof(request), MSG_DONTWAIT) != static_cast<ssize_t>(sizeof(request))) {
            return -1;
        }

        const QDeadlineTimer deadline(pingTimeoutMs);
        pollfd socketPoll { fd, POLLIN, 0 };
        while (!deadline.hasExpired()) {
            const int ready = poll(&socketPoll, 1, static_cast<int>(deadline.remainingTime()));
            if (ready < 0 && errno == EINTR) {
                continue;
            }
            if (ready != 1 || !(socketPoll.revents & POLLIN)) {
                break;
            }

            quint8 buffer[60 + sizeof(EchoHeader)];
            const auto length = recv(fd, buffer, sizeof(buffer), MSG_DONTWAIT);
            qsizetype headerOffset = 0;
    #ifdef Q_OS_DARWIN
            if (!ipv6) {
                if (length < 20 || (buffer[0] >> 4) != 4) {
                    continue;
                }
                headerOffset = (buffer[0] & 0x0f) * 4;
                if (headerOffset < 20) {
                    continue;
                }
            }
    #endif
            if (length < headerOffset + static_cast<qsizetype>(sizeof(EchoHeader))) {
                continue;
            }
            EchoHeader reply {};
            std::memcpy(&reply, buffer + headerOffset, sizeof(reply));
            if (reply.type == (ipv6 ? ICMP6_ECHO_REPLY : ICMP_ECHOREPLY) && reply.code == 0
                && reply.sequence == request.sequence) {
                return static_cast<int>(elapsed.elapsed());
            }
        }
        return -1;
    }
#endif
}

int ConnectionPing::measure(const QHostAddress &address)
{
    if (address.isNull()) {
        return -1;
    }
    return measureEcho(address, address.protocol() == QAbstractSocket::IPv6Protocol);
}
