#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QNetworkDatagram>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QThread>
#include <QUdpSocket>
#include <QtEndian>
#include <atomic>

#include "../daemon/socks5udprelay.h"

namespace {

class MockSocks5UdpServer : public QObject {
  Q_OBJECT

 public:
  explicit MockSocks5UdpServer(const QString& expectedUser = QString(),
                               const QString& expectedPass = QString(),
                               bool returnZeroBindAddr = false,
                               QObject* parent = nullptr)
      : QObject(parent),
        m_tcpServer(this),
        m_udpRelay(this),
        m_expectedUser(expectedUser),
        m_expectedPass(expectedPass),
        m_returnZeroBindAddr(returnZeroBindAddr) {}

  bool start(quint16 targetPort) {
    m_targetPort = targetPort;
    if (!m_udpRelay.bind(QHostAddress::LocalHost, 0)) {
      return false;
    }
    connect(&m_udpRelay, &QUdpSocket::readyRead, this,
            &MockSocks5UdpServer::onRelayDatagram);

    if (!m_tcpServer.listen(QHostAddress::LocalHost, 0)) {
      return false;
    }
    connect(&m_tcpServer, &QTcpServer::newConnection, this,
            &MockSocks5UdpServer::onNewTcpConnection);
    return true;
  }

  quint16 port() const { return m_tcpServer.serverPort(); }
  int sessionCount() const { return m_sessionCount; }

  void dropActiveControlConnection() {
    if (m_activeControl) {
      m_activeControl->disconnectFromHost();
      m_activeControl->close();
      m_activeControl = nullptr;
    }
  }

 private slots:
  void onNewTcpConnection() {
    while (QTcpSocket* client = m_tcpServer.nextPendingConnection()) {
      m_activeControl = client;
      m_state = HandshakeState::Greeting;
      connect(client, &QTcpSocket::readyRead, this,
              [this, client]() { handleTcpData(client); });
      connect(client, &QTcpSocket::disconnected, client, &QObject::deleteLater);
    }
  }

  void onRelayDatagram() {
    while (m_udpRelay.hasPendingDatagrams()) {
      const QNetworkDatagram dg = m_udpRelay.receiveDatagram();
      if (!dg.isValid()) {
        continue;
      }
      const QByteArray raw = dg.data();
      if (dg.senderAddress() == QHostAddress::LocalHost &&
          dg.senderPort() == m_targetPort) {
        if (m_clientUdpPort != 0) {
          QByteArray wrapped =
              Socks5UdpRelay::buildUdpHeader(QStringLiteral("127.0.0.1"),
                                             m_targetPort);
          wrapped.append(raw);
          m_udpRelay.writeDatagram(wrapped, QHostAddress::LocalHost,
                                   m_clientUdpPort);
        }
        continue;
      }

      const int hdrLen = Socks5UdpRelay::parseUdpHeaderLength(raw);
      if (hdrLen < 0 || hdrLen >= raw.size()) {
        continue;
      }

      m_clientUdpPort = static_cast<quint16>(dg.senderPort());
      const QByteArray payload = raw.mid(hdrLen);
      m_udpRelay.writeDatagram(payload, QHostAddress::LocalHost, m_targetPort);
    }
  }

 private:
  enum class HandshakeState { Greeting, Auth, Request, Associated };

  void handleTcpData(QTcpSocket* client) {
    if (m_state == HandshakeState::Greeting) {
      if (client->bytesAvailable() < 3) {
        return;
      }
      const QByteArray hdr = client->peek(2);
      const int nMethods = static_cast<quint8>(hdr.at(1));
      if (client->bytesAvailable() < 2 + nMethods) {
        return;
      }
      const QByteArray greeting = client->read(2 + nMethods);
      const QByteArray methods = greeting.mid(2);
      if (!m_expectedUser.isEmpty()) {
        if (!methods.contains(char(0x02))) {
          client->write(QByteArray("\x05\xFF", 2));
          client->disconnectFromHost();
          return;
        }
        client->write(QByteArray("\x05\x02", 2));
        m_state = HandshakeState::Auth;
      } else {
        client->write(QByteArray("\x05\x00", 2));
        m_state = HandshakeState::Request;
      }
    }

    if (m_state == HandshakeState::Auth) {
      if (client->bytesAvailable() < 2) {
        return;
      }
      const QByteArray buf = client->peek(client->bytesAvailable());
      const int uLen = static_cast<quint8>(buf.at(1));
      if (buf.size() < 2 + uLen + 1) {
        return;
      }
      const int pLen = static_cast<quint8>(buf.at(2 + uLen));
      if (buf.size() < 3 + uLen + pLen) {
        return;
      }
      const QByteArray auth = client->read(3 + uLen + pLen);
      const QString user = QString::fromUtf8(auth.mid(2, uLen));
      const QString pass = QString::fromUtf8(auth.mid(3 + uLen, pLen));
      if (user != m_expectedUser || pass != m_expectedPass) {
        client->write(QByteArray("\x01\x01", 2));
        client->disconnectFromHost();
        return;
      }
      client->write(QByteArray("\x01\x00", 2));
      m_state = HandshakeState::Request;
    }

    if (m_state == HandshakeState::Request) {
      if (client->bytesAvailable() < 10) {
        return;
      }
      const QByteArray req = client->read(10);
      if (static_cast<quint8>(req.at(1)) != 0x03) {
        client->write(QByteArray("\x05\x07\x00\x01\x00\x00\x00\x00\x00\x00", 10));
        client->disconnectFromHost();
        return;
      }
      QByteArray reply;
      reply.append(char(0x05));
      reply.append(char(0x00));
      reply.append(char(0x00));
      reply.append(char(0x01));
      if (m_returnZeroBindAddr) {
        reply.append(QByteArray(4, '\0'));
      } else {
        const quint32 ip = qToBigEndian(QHostAddress(QHostAddress::LocalHost).toIPv4Address());
        reply.append(reinterpret_cast<const char*>(&ip), 4);
      }
      const quint16 relayPort = qToBigEndian(m_udpRelay.localPort());
      reply.append(reinterpret_cast<const char*>(&relayPort), 2);
      client->write(reply);
      m_state = HandshakeState::Associated;
      ++m_sessionCount;
    }
  }

  QTcpServer m_tcpServer;
  QUdpSocket m_udpRelay;
  QTcpSocket* m_activeControl = nullptr;
  HandshakeState m_state = HandshakeState::Greeting;
  QString m_expectedUser;
  QString m_expectedPass;
  bool m_returnZeroBindAddr = false;
  quint16 m_targetPort = 0;
  quint16 m_clientUdpPort = 0;
  std::atomic<int> m_sessionCount{0};
};

class ThreadedMockProxy {
 public:
  ThreadedMockProxy(const QString& user = QString(),
                    const QString& pass = QString(),
                    bool returnZeroBindAddr = false)
      : m_user(user), m_pass(pass), m_returnZero(returnZeroBindAddr) {}

  ~ThreadedMockProxy() { stop(); }

  bool start(quint16 targetPort) {
    m_thread.start();
    m_server = new MockSocks5UdpServer(m_user, m_pass, m_returnZero);
    m_server->moveToThread(&m_thread);
    bool ok = false;
    QMetaObject::invokeMethod(
        m_server,
        [this, targetPort, &ok]() {
          ok = m_server->start(targetPort);
          if (ok) {
            m_port = m_server->port();
          }
        },
        Qt::BlockingQueuedConnection);
    return ok;
  }

  void stop() {
    if (m_server) {
      QMetaObject::invokeMethod(m_server, [s = m_server]() { delete s; },
                                Qt::BlockingQueuedConnection);
      m_server = nullptr;
    }
    if (m_thread.isRunning()) {
      m_thread.quit();
      m_thread.wait();
    }
  }

  quint16 port() const { return m_port; }
  int sessionCount() const { return m_server ? m_server->sessionCount() : 0; }

  void dropActiveControlConnection() {
    if (m_server) {
      QMetaObject::invokeMethod(
          m_server, [s = m_server]() { s->dropActiveControlConnection(); },
          Qt::BlockingQueuedConnection);
    }
  }

 private:
  QString m_user;
  QString m_pass;
  bool m_returnZero = false;
  QThread m_thread;
  MockSocks5UdpServer* m_server = nullptr;
  quint16 m_port = 0;
};

class MockUdpEchoServer : public QObject {
  Q_OBJECT

 public:
  bool start() {
    if (!m_socket.bind(QHostAddress::LocalHost, 0)) {
      return false;
    }
    connect(&m_socket, &QUdpSocket::readyRead, this, [this]() {
      while (m_socket.hasPendingDatagrams()) {
        const QNetworkDatagram dg = m_socket.receiveDatagram();
        if (!dg.isValid()) {
          continue;
        }
        QByteArray resp = QByteArrayLiteral("ECHO:") + dg.data();
        m_socket.writeDatagram(resp, dg.senderAddress(), dg.senderPort());
      }
    });
    return true;
  }

  quint16 port() const { return m_socket.localPort(); }

 private:
  QUdpSocket m_socket;
};

QByteArray roundTripUdp(quint16 relayLocalPort, const QByteArray& payload,
                        int timeoutMs = 2000) {
  QUdpSocket client;
  if (!client.bind(QHostAddress::LocalHost, 0)) {
    return {};
  }
  client.writeDatagram(payload, QHostAddress::LocalHost, relayLocalPort);

  QElapsedTimer timer;
  timer.start();
  while (timer.elapsed() < timeoutMs) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    if (client.hasPendingDatagrams()) {
      return client.receiveDatagram().data();
    }
  }
  return {};
}

}  // namespace

class TestSocks5UdpRelay : public QObject {
  Q_OBJECT

 private slots:
  void testHeaderBuildAndParse() {
    const QByteArray v4 =
        Socks5UdpRelay::buildUdpHeader(QStringLiteral("1.2.3.4"), 51820);
    QCOMPARE(v4.size(), 10);
    QCOMPARE(static_cast<quint8>(v4.at(3)), quint8(0x01));
    QCOMPARE(Socks5UdpRelay::parseUdpHeaderLength(v4 + QByteArray("hello")), 10);

    const QByteArray v6 =
        Socks5UdpRelay::buildUdpHeader(QStringLiteral("2001:db8::1"), 51820);
    QCOMPARE(v6.size(), 22);
    QCOMPARE(static_cast<quint8>(v6.at(3)), quint8(0x04));
    QCOMPARE(Socks5UdpRelay::parseUdpHeaderLength(v6 + QByteArray("hello")), 22);

    const QByteArray dom =
        Socks5UdpRelay::buildUdpHeader(QStringLiteral("vpn.example.com"), 443);
    QCOMPARE(dom.size(), 5 + 15 + 2);
    QCOMPARE(static_cast<quint8>(dom.at(3)), quint8(0x03));
    QCOMPARE(Socks5UdpRelay::parseUdpHeaderLength(dom + QByteArray("x")), 22);

    QByteArray frag = v4;
    frag[2] = 0x01;
    QCOMPARE(Socks5UdpRelay::parseUdpHeaderLength(frag), -1);
    QCOMPARE(Socks5UdpRelay::parseUdpHeaderLength(QByteArray("\x00\x00\x00", 3)), -1);

    const QHostAddress lan(QStringLiteral("192.168.1.50"));
    const QHostAddress lo(QHostAddress::LocalHost);
    const QHostAddress any(QHostAddress::AnyIPv4);
    const QHostAddress explicitRelay(QStringLiteral("192.168.1.51"));
    QCOMPARE(Socks5UdpRelay::resolveRelayAddress(lan, lo), lan);
    QCOMPARE(Socks5UdpRelay::resolveRelayAddress(lan, any), lan);
    QCOMPARE(Socks5UdpRelay::resolveRelayAddress(lan, explicitRelay), explicitRelay);
    QCOMPARE(Socks5UdpRelay::resolveRelayAddress(lo, lo), lo);
    QCOMPARE(Socks5UdpRelay::resolveRelayAddress(lo, any), lo);
  }

  void testEndToEndNoAuthAndZeroBindAddr() {
    MockUdpEchoServer echo;
    QVERIFY(echo.start());

    ThreadedMockProxy proxy(QString(), QString(), true);
    QVERIFY(proxy.start(echo.port()));

    Socks5UdpRelay relay;
    QVERIFY(relay.start(QStringLiteral("127.0.0.1"), proxy.port(), QString(),
                        QString(), QStringLiteral("127.0.0.1"), echo.port()));
    QVERIFY(relay.localPort() > 0);

    const QByteArray resp = roundTripUdp(relay.localPort(), QByteArray("awg-handshake-1"));
    QCOMPARE(resp, QByteArray("ECHO:awg-handshake-1"));

    relay.stop();
    QVERIFY(!relay.isRunning());
  }

  void testEndToEndUserPassAuthAndRejectBadPassword() {
    MockUdpEchoServer echo;
    QVERIFY(echo.start());

    ThreadedMockProxy proxy(QStringLiteral("alice"), QStringLiteral("s3cr3t"));
    QVERIFY(proxy.start(echo.port()));

    Socks5UdpRelay badRelay;
    QVERIFY(!badRelay.start(QStringLiteral("127.0.0.1"), proxy.port(),
                            QStringLiteral("alice"), QStringLiteral("wrong"),
                            QStringLiteral("127.0.0.1"), echo.port()));

    Socks5UdpRelay goodRelay;
    QVERIFY(goodRelay.start(QStringLiteral("127.0.0.1"), proxy.port(),
                            QStringLiteral("alice"), QStringLiteral("s3cr3t"),
                            QStringLiteral("127.0.0.1"), echo.port()));

    const QByteArray resp = roundTripUdp(goodRelay.localPort(), QByteArray("awg-auth-ok"));
    QCOMPARE(resp, QByteArray("ECHO:awg-auth-ok"));
    goodRelay.stop();
  }

  void testControlDropAutoReconnect() {
    MockUdpEchoServer echo;
    QVERIFY(echo.start());

    ThreadedMockProxy proxy;
    QVERIFY(proxy.start(echo.port()));

    Socks5UdpRelay relay;
    QVERIFY(relay.start(QStringLiteral("127.0.0.1"), proxy.port(), QString(),
                        QString(), QStringLiteral("127.0.0.1"), echo.port()));
    QCOMPARE(roundTripUdp(relay.localPort(), QByteArray("before-drop")),
             QByteArray("ECHO:before-drop"));

    proxy.dropActiveControlConnection();

    QElapsedTimer timer;
    timer.start();
    while (proxy.sessionCount() < 2 && timer.elapsed() < 3000) {
      QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
    }
    QVERIFY(proxy.sessionCount() >= 2);

    QCOMPARE(roundTripUdp(relay.localPort(), QByteArray("after-reconnect")),
             QByteArray("ECHO:after-reconnect"));
    relay.stop();
  }
};

QTEST_MAIN(TestSocks5UdpRelay)
#include "testSocks5UdpRelay.moc"
