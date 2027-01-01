#include "socks5udprelay.h"

#include <QElapsedTimer>
#include <QHostInfo>
#include <QNetworkDatagram>
#include <QNetworkProxy>
#include <QtEndian>

namespace {

constexpr quint8 SOCKS5_VERSION = 0x05;
constexpr quint8 SOCKS5_AUTH_NONE = 0x00;
constexpr quint8 SOCKS5_AUTH_USERPASS = 0x02;
constexpr quint8 SOCKS5_CMD_UDP_ASSOCIATE = 0x03;
constexpr quint8 SOCKS5_ATYP_IPV4 = 0x01;
constexpr quint8 SOCKS5_ATYP_DOMAIN = 0x03;
constexpr quint8 SOCKS5_ATYP_IPV6 = 0x04;
constexpr int HANDSHAKE_TIMEOUT_MS = 5000;
constexpr int SOCKET_BUFFER_SIZE = 2 * 1024 * 1024;
constexpr int INITIAL_RECONNECT_DELAY_MS = 500;
constexpr int MAX_RECONNECT_DELAY_MS = 3000;

QHostAddress resolveHostAddress(const QString& host) {
  QHostAddress direct;
  if (direct.setAddress(host)) {
    return direct;
  }
  const QHostInfo info = QHostInfo::fromName(host);
  if (info.error() != QHostInfo::NoError || info.addresses().isEmpty()) {
    return QHostAddress();
  }
  for (const QHostAddress& addr : info.addresses()) {
    if (addr.protocol() == QAbstractSocket::IPv4Protocol) {
      return addr;
    }
  }
  return info.addresses().first();
}

}  // namespace

Socks5UdpRelay::Socks5UdpRelay(QObject* parent) : QObject(parent) {
  m_reconnectTimer.setSingleShot(true);
  connect(&m_reconnectTimer, &QTimer::timeout, this,
          &Socks5UdpRelay::onReconnectTimeout);
}

Socks5UdpRelay::~Socks5UdpRelay() { stop(); }

quint16 Socks5UdpRelay::localPort() const {
  return m_localSocket ? m_localSocket->localPort() : 0;
}

bool Socks5UdpRelay::start(const QString& proxyHost, quint16 proxyPort,
                           const QString& username, const QString& password,
                           const QString& targetHost, quint16 targetPort) {
  stop();

  if (proxyHost.trimmed().isEmpty() || proxyPort == 0 ||
      targetHost.trimmed().isEmpty() || targetPort == 0) {
    m_lastError = QStringLiteral("Invalid SOCKS5 proxy or target endpoint");
    return false;
  }

  m_proxyHost = proxyHost.trimmed();
  m_proxyPort = proxyPort;
  m_username = username;
  m_password = password;
  m_targetHost = targetHost.trimmed();
  m_targetPort = targetPort;
  m_targetUdpHeader = buildUdpHeader(m_targetHost, m_targetPort);
  if (m_targetUdpHeader.isEmpty()) {
    m_lastError = QStringLiteral("Invalid SOCKS5 target host");
    return false;
  }

  m_localSocket = std::make_unique<QUdpSocket>();
  m_localSocket->setProxy(QNetworkProxy::NoProxy);
  if (!m_localSocket->bind(QHostAddress::LocalHost, 0)) {
    m_lastError = m_localSocket->errorString();
    stop();
    return false;
  }
  m_localSocket->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption,
                                 SOCKET_BUFFER_SIZE);
  m_localSocket->setSocketOption(QAbstractSocket::SendBufferSizeSocketOption,
                                 SOCKET_BUFFER_SIZE);
  connect(m_localSocket.get(), &QUdpSocket::readyRead, this,
          &Socks5UdpRelay::onLocalReadyRead);

  if (!establishSession()) {
    stop();
    return false;
  }

  m_running = true;
  m_reconnectDelayMs = INITIAL_RECONNECT_DELAY_MS;
  return true;
}

void Socks5UdpRelay::stop() {
  m_running = false;
  m_reconnectTimer.stop();
  closeSession();
  if (m_localSocket) {
    m_localSocket->disconnect(this);
    m_localSocket->close();
    m_localSocket.reset();
  }
  m_lastClientAddress.clear();
  m_lastClientPort = 0;
}

void Socks5UdpRelay::closeSession() {
  if (m_remoteSocket) {
    m_remoteSocket->disconnect(this);
    m_remoteSocket->close();
    m_remoteSocket.reset();
  }
  if (m_controlSocket) {
    m_controlSocket->disconnect(this);
    m_controlSocket->abort();
    m_controlSocket.reset();
  }
  m_relayAddress.clear();
  m_relayPort = 0;
}

bool Socks5UdpRelay::readExact(QTcpSocket* socket, QByteArray& out, int size,
                               int timeoutMs) {
  out.clear();
  out.reserve(size);
  QElapsedTimer timer;
  timer.start();

  while (out.size() < size) {
    if (socket->bytesAvailable() > 0) {
      out.append(socket->read(size - out.size()));
      continue;
    }
    const int remaining = timeoutMs - static_cast<int>(timer.elapsed());
    if (remaining <= 0 || !socket->waitForReadyRead(remaining)) {
      return false;
    }
  }
  return true;
}

bool Socks5UdpRelay::establishSession() {
  closeSession();

  const QHostAddress proxyAddress = resolveHostAddress(m_proxyHost);
  if (proxyAddress.isNull()) {
    m_lastError = QStringLiteral("Unable to resolve SOCKS5 proxy host");
    return false;
  }

  auto tcp = std::make_unique<QTcpSocket>();
  tcp->setProxy(QNetworkProxy::NoProxy);
  tcp->connectToHost(proxyAddress, m_proxyPort);
  if (!tcp->waitForConnected(HANDSHAKE_TIMEOUT_MS)) {
    m_lastError = tcp->errorString();
    return false;
  }
  tcp->setSocketOption(QAbstractSocket::LowDelayOption, 1);
  tcp->setSocketOption(QAbstractSocket::KeepAliveOption, 1);

  QByteArray greeting;
  greeting.append(static_cast<char>(SOCKS5_VERSION));
  if (!m_username.isEmpty()) {
    greeting.append(static_cast<char>(2));
    greeting.append(static_cast<char>(SOCKS5_AUTH_NONE));
    greeting.append(static_cast<char>(SOCKS5_AUTH_USERPASS));
  } else {
    greeting.append(static_cast<char>(1));
    greeting.append(static_cast<char>(SOCKS5_AUTH_NONE));
  }
  if (tcp->write(greeting) != greeting.size() ||
      !tcp->waitForBytesWritten(HANDSHAKE_TIMEOUT_MS)) {
    m_lastError = QStringLiteral("Failed to write SOCKS5 greeting");
    return false;
  }

  QByteArray methodReply;
  if (!readExact(tcp.get(), methodReply, 2, HANDSHAKE_TIMEOUT_MS)) {
    m_lastError = QStringLiteral("Failed to read SOCKS5 auth reply");
    return false;
  }
  const quint8 ver = static_cast<quint8>(methodReply.at(0));
  const quint8 method = static_cast<quint8>(methodReply.at(1));
  if (ver != SOCKS5_VERSION) {
    m_lastError = QStringLiteral("Invalid SOCKS5 version");
    return false;
  }

  if (method == SOCKS5_AUTH_USERPASS) {
    const QByteArray userBytes = m_username.toUtf8();
    const QByteArray passBytes = m_password.toUtf8();
    if (userBytes.size() > 255 || passBytes.size() > 255) {
      m_lastError = QStringLiteral("SOCKS5 credentials exceed 255 bytes");
      return false;
    }
    QByteArray authReq;
    authReq.append(static_cast<char>(0x01));
    authReq.append(static_cast<char>(userBytes.size()));
    authReq.append(userBytes);
    authReq.append(static_cast<char>(passBytes.size()));
    authReq.append(passBytes);
    if (tcp->write(authReq) != authReq.size() ||
        !tcp->waitForBytesWritten(HANDSHAKE_TIMEOUT_MS)) {
      m_lastError = QStringLiteral("Failed to write SOCKS5 auth request");
      return false;
    }

    QByteArray authReply;
    if (!readExact(tcp.get(), authReply, 2, HANDSHAKE_TIMEOUT_MS) ||
        static_cast<quint8>(authReply.at(1)) != 0x00) {
      m_lastError = QStringLiteral("SOCKS5 authentication failed");
      return false;
    }
  } else if (method != SOCKS5_AUTH_NONE) {
    m_lastError = QStringLiteral("SOCKS5 authentication method rejected");
    return false;
  }

  QByteArray assocReq;
  assocReq.append(static_cast<char>(SOCKS5_VERSION));
  assocReq.append(static_cast<char>(SOCKS5_CMD_UDP_ASSOCIATE));
  assocReq.append(static_cast<char>(0x00));
  assocReq.append(static_cast<char>(SOCKS5_ATYP_IPV4));
  assocReq.append(QByteArray(6, '\0'));
  if (tcp->write(assocReq) != assocReq.size() ||
      !tcp->waitForBytesWritten(HANDSHAKE_TIMEOUT_MS)) {
    m_lastError = QStringLiteral("Failed to write SOCKS5 UDP ASSOCIATE");
    return false;
  }

  QByteArray assocHdr;
  if (!readExact(tcp.get(), assocHdr, 4, HANDSHAKE_TIMEOUT_MS)) {
    m_lastError = QStringLiteral("Failed to read SOCKS5 UDP ASSOCIATE reply");
    return false;
  }
  if (static_cast<quint8>(assocHdr.at(0)) != SOCKS5_VERSION ||
      static_cast<quint8>(assocHdr.at(1)) != 0x00) {
    m_lastError = QStringLiteral("SOCKS5 UDP ASSOCIATE rejected");
    return false;
  }

  const quint8 atyp = static_cast<quint8>(assocHdr.at(3));
  QHostAddress bndAddr;
  if (atyp == SOCKS5_ATYP_IPV4) {
    QByteArray addrBytes;
    if (!readExact(tcp.get(), addrBytes, 4, HANDSHAKE_TIMEOUT_MS)) {
      m_lastError = QStringLiteral("Failed to read SOCKS5 IPv4 bind address");
      return false;
    }
    quint32 ipv4 = qFromBigEndian<quint32>(
        reinterpret_cast<const uchar*>(addrBytes.constData()));
    bndAddr = QHostAddress(ipv4);
  } else if (atyp == SOCKS5_ATYP_IPV6) {
    QByteArray addrBytes;
    if (!readExact(tcp.get(), addrBytes, 16, HANDSHAKE_TIMEOUT_MS)) {
      m_lastError = QStringLiteral("Failed to read SOCKS5 IPv6 bind address");
      return false;
    }
    bndAddr = QHostAddress(
        reinterpret_cast<const quint8*>(addrBytes.constData()));
  } else if (atyp == SOCKS5_ATYP_DOMAIN) {
    QByteArray lenByte;
    if (!readExact(tcp.get(), lenByte, 1, HANDSHAKE_TIMEOUT_MS)) {
      m_lastError = QStringLiteral("Failed to read SOCKS5 domain length");
      return false;
    }
    const int domainLen = static_cast<quint8>(lenByte.at(0));
    QByteArray domainBytes;
    if (!readExact(tcp.get(), domainBytes, domainLen, HANDSHAKE_TIMEOUT_MS)) {
      m_lastError = QStringLiteral("Failed to read SOCKS5 domain");
      return false;
    }
    bndAddr = resolveHostAddress(QString::fromUtf8(domainBytes));
  } else {
    m_lastError = QStringLiteral("Unsupported SOCKS5 ATYP");
    return false;
  }

  QByteArray portBytes;
  if (!readExact(tcp.get(), portBytes, 2, HANDSHAKE_TIMEOUT_MS)) {
    m_lastError = QStringLiteral("Failed to read SOCKS5 UDP relay port");
    return false;
  }
  const quint16 bndPort = qFromBigEndian<quint16>(
      reinterpret_cast<const uchar*>(portBytes.constData()));
  if (bndPort == 0) {
    m_lastError = QStringLiteral("Invalid SOCKS5 UDP relay port");
    return false;
  }

  m_relayAddress = resolveRelayAddress(proxyAddress, bndAddr);
  m_relayPort = bndPort;

  auto udp = std::make_unique<QUdpSocket>();
  udp->setProxy(QNetworkProxy::NoProxy);
  const QHostAddress bindAddr =
      m_relayAddress.protocol() == QAbstractSocket::IPv6Protocol
          ? QHostAddress(QHostAddress::AnyIPv6)
          : QHostAddress(QHostAddress::AnyIPv4);
  if (!udp->bind(bindAddr, 0)) {
    m_lastError = udp->errorString();
    return false;
  }
  udp->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption,
                       SOCKET_BUFFER_SIZE);
  udp->setSocketOption(QAbstractSocket::SendBufferSizeSocketOption,
                       SOCKET_BUFFER_SIZE);

  m_controlSocket = std::move(tcp);
  m_remoteSocket = std::move(udp);

  QTcpSocket* controlPtr = m_controlSocket.get();
  connect(
      controlPtr, &QTcpSocket::disconnected, this,
      [this, controlPtr]() {
        if (m_controlSocket.get() == controlPtr) {
          onControlDisconnected();
        }
      },
      Qt::QueuedConnection);
  connect(
      controlPtr, &QTcpSocket::errorOccurred, this,
      [this, controlPtr](QAbstractSocket::SocketError) {
        if (m_controlSocket.get() == controlPtr) {
          onControlDisconnected();
        }
      },
      Qt::QueuedConnection);
  connect(m_remoteSocket.get(), &QUdpSocket::readyRead, this,
          &Socks5UdpRelay::onRemoteReadyRead);

  return true;
}

void Socks5UdpRelay::onLocalReadyRead() {
  if (!m_localSocket) {
    return;
  }
  while (m_localSocket->hasPendingDatagrams()) {
    const QNetworkDatagram datagram = m_localSocket->receiveDatagram();
    if (!datagram.isValid() || !datagram.senderAddress().isLoopback()) {
      continue;
    }

    m_lastClientAddress = datagram.senderAddress();
    m_lastClientPort = static_cast<quint16>(datagram.senderPort());

    if (!m_remoteSocket || m_relayPort == 0) {
      continue;
    }

    QByteArray wrapped;
    wrapped.reserve(m_targetUdpHeader.size() + datagram.data().size());
    wrapped.append(m_targetUdpHeader);
    wrapped.append(datagram.data());
    m_remoteSocket->writeDatagram(wrapped, m_relayAddress, m_relayPort);
  }
}

void Socks5UdpRelay::onRemoteReadyRead() {
  if (!m_remoteSocket || !m_localSocket) {
    return;
  }
  while (m_remoteSocket->hasPendingDatagrams()) {
    const QNetworkDatagram datagram = m_remoteSocket->receiveDatagram();
    if (!datagram.isValid() || m_lastClientPort == 0) {
      continue;
    }
    const QByteArray data = datagram.data();
    const int headerLen = parseUdpHeaderLength(data);
    if (headerLen < 0 || headerLen >= data.size()) {
      continue;
    }
    m_localSocket->writeDatagram(data.constData() + headerLen,
                                 data.size() - headerLen, m_lastClientAddress,
                                 m_lastClientPort);
  }
}

void Socks5UdpRelay::onControlDisconnected() {
  if (!m_running) {
    return;
  }
  closeSession();
  scheduleReconnect();
}

void Socks5UdpRelay::scheduleReconnect() {
  if (!m_running || m_reconnectTimer.isActive()) {
    return;
  }
  m_reconnectTimer.start(m_reconnectDelayMs);
}

void Socks5UdpRelay::onReconnectTimeout() {
  if (!m_running) {
    return;
  }
  if (establishSession()) {
    m_reconnectDelayMs = INITIAL_RECONNECT_DELAY_MS;
    return;
  }
  m_reconnectDelayMs = qMin(m_reconnectDelayMs * 2, MAX_RECONNECT_DELAY_MS);
  scheduleReconnect();
}

QByteArray Socks5UdpRelay::buildUdpHeader(const QString& host, quint16 port) {
  QString trimmed = host.trimmed();
  if (trimmed.startsWith('[') && trimmed.endsWith(']')) {
    trimmed = trimmed.mid(1, trimmed.size() - 2);
  }
  if (trimmed.isEmpty()) {
    return {};
  }

  QByteArray header;
  header.append(static_cast<char>(0x00));
  header.append(static_cast<char>(0x00));
  header.append(static_cast<char>(0x00));

  QHostAddress addr;
  if (addr.setAddress(trimmed)) {
    if (addr.protocol() == QAbstractSocket::IPv4Protocol) {
      header.append(static_cast<char>(SOCKS5_ATYP_IPV4));
      quint32 ipv4 = qToBigEndian(addr.toIPv4Address());
      header.append(reinterpret_cast<const char*>(&ipv4), sizeof(ipv4));
    } else if (addr.protocol() == QAbstractSocket::IPv6Protocol) {
      header.append(static_cast<char>(SOCKS5_ATYP_IPV6));
      const Q_IPV6ADDR ipv6 = addr.toIPv6Address();
      header.append(reinterpret_cast<const char*>(ipv6.c), 16);
    } else {
      return {};
    }
  } else {
    const QByteArray domain = trimmed.toUtf8();
    if (domain.isEmpty() || domain.size() > 255) {
      return {};
    }
    header.append(static_cast<char>(SOCKS5_ATYP_DOMAIN));
    header.append(static_cast<char>(domain.size()));
    header.append(domain);
  }

  const quint16 portBe = qToBigEndian(port);
  header.append(reinterpret_cast<const char*>(&portBe), sizeof(portBe));
  return header;
}

int Socks5UdpRelay::parseUdpHeaderLength(const QByteArray& datagram) {
  if (datagram.size() < 4) {
    return -1;
  }
  if (datagram.at(0) != 0 || datagram.at(1) != 0 || datagram.at(2) != 0) {
    return -1;
  }
  const quint8 atyp = static_cast<quint8>(datagram.at(3));
  int headerLen = -1;
  if (atyp == SOCKS5_ATYP_IPV4) {
    headerLen = 4 + 4 + 2;
  } else if (atyp == SOCKS5_ATYP_IPV6) {
    headerLen = 4 + 16 + 2;
  } else if (atyp == SOCKS5_ATYP_DOMAIN) {
    if (datagram.size() < 5) {
      return -1;
    }
    headerLen = 5 + static_cast<quint8>(datagram.at(4)) + 2;
  } else {
    return -1;
  }
  return datagram.size() >= headerLen ? headerLen : -1;
}

QHostAddress Socks5UdpRelay::resolveRelayAddress(
    const QHostAddress& proxyAddress, const QHostAddress& bndAddr) {
  const bool useProxyAddress =
      bndAddr.isNull() || bndAddr == QHostAddress(QHostAddress::AnyIPv4) ||
      bndAddr == QHostAddress(QHostAddress::AnyIPv6) ||
      bndAddr == QHostAddress(QHostAddress::Any) ||
      (bndAddr.isLoopback() && !proxyAddress.isLoopback());
  return useProxyAddress ? proxyAddress : bndAddr;
}
