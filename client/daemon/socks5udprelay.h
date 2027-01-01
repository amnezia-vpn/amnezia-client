#ifndef SOCKS5UDPRELAY_H
#define SOCKS5UDPRELAY_H

#include <QByteArray>
#include <QHostAddress>
#include <QObject>
#include <QString>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>

#include <memory>

class Socks5UdpRelay : public QObject {
  Q_OBJECT

 public:
  explicit Socks5UdpRelay(QObject* parent = nullptr);
  ~Socks5UdpRelay() override;

  bool start(const QString& proxyHost, quint16 proxyPort,
             const QString& username, const QString& password,
             const QString& targetHost, quint16 targetPort);
  void stop();

  bool isRunning() const { return m_running; }
  quint16 localPort() const;
  QString lastError() const { return m_lastError; }

  static QByteArray buildUdpHeader(const QString& host, quint16 port);
  static int parseUdpHeaderLength(const QByteArray& datagram);
  static QHostAddress resolveRelayAddress(const QHostAddress& proxyAddress,
                                          const QHostAddress& bndAddr);

 private slots:
  void onLocalReadyRead();
  void onRemoteReadyRead();
  void onControlDisconnected();
  void onReconnectTimeout();

 private:
  bool establishSession();
  void closeSession();
  void scheduleReconnect();
  bool readExact(QTcpSocket* socket, QByteArray& out, int size, int timeoutMs);

  bool m_running = false;
  QString m_proxyHost;
  quint16 m_proxyPort = 0;
  QString m_username;
  QString m_password;
  QString m_targetHost;
  quint16 m_targetPort = 0;
  QByteArray m_targetUdpHeader;

  QHostAddress m_relayAddress;
  quint16 m_relayPort = 0;

  QHostAddress m_lastClientAddress;
  quint16 m_lastClientPort = 0;

  std::unique_ptr<QUdpSocket> m_localSocket;
  std::unique_ptr<QTcpSocket> m_controlSocket;
  std::unique_ptr<QUdpSocket> m_remoteSocket;
  QTimer m_reconnectTimer;
  int m_reconnectDelayMs = 500;
  QString m_lastError;
};

#endif  // SOCKS5UDPRELAY_H
