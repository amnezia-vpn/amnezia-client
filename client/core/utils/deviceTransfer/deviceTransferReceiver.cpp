#include "deviceTransferReceiver.h"

#include <utility>

#include <QTcpSocket>

#include "logger.h"

namespace
{
    Logger logger("DeviceTransferReceiver");

    constexpr int maxHeaderSize = 8 * 1024;
    constexpr int maxBodySize = 16 * 1024 * 1024;
    constexpr QLatin1String transferPath("/transfer");
    constexpr QLatin1String pingPath("/ping");
    constexpr char pingRequest[] = "GET /ping HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n";
    constexpr QLatin1String pingResponsePrefix("HTTP/1.1 204");
    constexpr QLatin1String contentLengthHeader("content-length:");

    QByteArray reasonPhrase(int statusCode)
    {
        switch (statusCode) {
        case 200: return "OK";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 410: return "Gone";
        case 413: return "Payload Too Large";
        default: return "Error";
        }
    }

    QString peerName(const QTcpSocket *socket)
    {
        return socket->peerAddress().toString() + ':' + QString::number(socket->peerPort());
    }
}

DeviceTransferReceiver::DeviceTransferReceiver(QObject *parent) : QObject(parent)
{
    connect(&m_server, &QTcpServer::newConnection, this, &DeviceTransferReceiver::handleNewConnection);
}

bool DeviceTransferReceiver::start(const QStringList &addresses, const QString &deviceName)
{
    stop();

    m_keys = deviceTransfer::KeyPair::generate();
    if (!m_keys) {
        logger.error() << "key pair generation failed";
        return false;
    }
    if (addresses.isEmpty()) {
        logger.error() << "no local addresses to listen for";
        return false;
    }

    if (!m_server.listen(QHostAddress::AnyIPv4, 0)) {
        logger.error() << "listen failed:" << m_server.errorString();
        return false;
    }

    m_isPackageAccepted = false;
    m_code.deviceName = deviceName;
    m_code.addresses = addresses;
    m_code.port = m_server.serverPort();
    m_code.publicKey = m_keys->publicKey;
    logger.info() << "listening on port" << m_code.port << "addresses" << addresses;
    return true;
}

void DeviceTransferReceiver::stop()
{
    dropProbe();
    if (m_server.isListening() || !m_buffers.isEmpty()) {
        logger.info() << "stopped, port" << m_server.serverPort() << "open connections" << m_buffers.size();
    }
    m_server.close();
    const auto buffers = std::exchange(m_buffers, { });
    for (auto it = buffers.cbegin(); it != buffers.cend(); ++it) {
        it.key()->disconnect(this);
        it.key()->abort();
        it.key()->deleteLater();
    }
    m_keys.reset();
    m_code = { };
}

deviceTransfer::TransferCode DeviceTransferReceiver::code() const
{
    return m_code;
}

bool DeviceTransferReceiver::checkIncomingConnections()
{
    if (!m_server.isListening() || m_code.addresses.isEmpty()) {
        return false;
    }
    if (m_probe) {
        return true;
    }

    QTcpSocket *probe = new QTcpSocket(this);
    m_probe = probe;

    connect(probe, &QTcpSocket::connected, probe, [probe]() { probe->write(pingRequest); });
    connect(probe, &QTcpSocket::readyRead, this, [this, probe]() {
        if (probe->canReadLine()) {
            finishIncomingCheck(probe->readLine().startsWith(pingResponsePrefix.latin1()));
        }
    });
    connect(probe, &QTcpSocket::errorOccurred, this, [this, probe](QAbstractSocket::SocketError error) {
        logger.warning() << "incoming check failed:" << error << probe->errorString();
        finishIncomingCheck(false);
    });
    connect(probe, &QTcpSocket::disconnected, this, [this]() { finishIncomingCheck(false); });

    logger.info() << "checking incoming connections on" << m_code.addresses.first() << "port" << m_code.port;
    probe->connectToHost(m_code.addresses.first(), m_code.port);
    return true;
}

void DeviceTransferReceiver::finishIncomingCheck(bool isAllowed)
{
    if (!m_probe) {
        return;
    }
    dropProbe();
    logger.info() << "incoming connections" << (isAllowed ? "allowed" : "blocked");
    emit incomingConnectionsChecked(isAllowed);
}

void DeviceTransferReceiver::dropProbe()
{
    QTcpSocket *probe = std::exchange(m_probe, nullptr);
    if (!probe) {
        return;
    }
    probe->disconnect();
    probe->deleteLater();
}

void DeviceTransferReceiver::handleNewConnection()
{
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        logger.info() << "connection from" << peerName(socket);
        m_buffers.insert(socket, { });
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { handleReadyRead(socket); });
        connect(socket, &QTcpSocket::errorOccurred, this, [socket](QAbstractSocket::SocketError error) {
            logger.warning() << "socket error from" << peerName(socket) << error << socket->errorString();
        });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket]() {
            logger.warning() << "peer" << peerName(socket) << "closed before a response, received"
                             << m_buffers.value(socket).size() << "bytes";
            m_buffers.remove(socket);
            socket->deleteLater();
        });
    }
}

void DeviceTransferReceiver::handleReadyRead(QTcpSocket *socket)
{
    if (!m_buffers.contains(socket)) {
        return;
    }

    QByteArray &buffer = m_buffers[socket];
    buffer.append(socket->readAll());
    logger.debug() << "received" << buffer.size() << "bytes from" << peerName(socket);

    const int headerEnd = buffer.indexOf("\r\n\r\n");
    if (headerEnd < 0) {
        if (buffer.size() > maxHeaderSize) {
            logger.warning() << "header exceeds" << maxHeaderSize << "bytes";
            respond(socket, 400);
        }
        return;
    }

    const QList<QByteArray> headerLines = buffer.left(headerEnd).split('\n');
    const QList<QByteArray> requestLine = headerLines.first().trimmed().split(' ');
    if (requestLine.size() >= 2 && requestLine.at(0) == "GET" && requestLine.at(1) == pingPath.latin1()) {
        respond(socket, 204);
        return;
    }
    if (requestLine.size() < 2 || requestLine.at(0) != "POST" || requestLine.at(1) != transferPath.latin1()) {
        logger.warning() << "unexpected request line:" << headerLines.first().trimmed().left(64);
        respond(socket, 404);
        return;
    }

    qint64 contentLength = -1;
    for (const QByteArray &line : headerLines) {
        const QByteArray trimmedLine = line.trimmed();
        if (trimmedLine.toLower().startsWith(contentLengthHeader.latin1())) {
            contentLength = trimmedLine.mid(contentLengthHeader.size()).trimmed().toLongLong();
        }
    }
    if (contentLength <= 0 || contentLength > maxBodySize) {
        logger.warning() << "bad content length" << QString::number(contentLength);
        respond(socket, 413);
        return;
    }

    const int bodyStart = headerEnd + 4;
    if (buffer.size() - bodyStart < contentLength) {
        logger.debug() << "waiting for body:" << buffer.size() - bodyStart << "of" << contentLength << "bytes";
        return;
    }

    if (m_isPackageAccepted || !m_keys) {
        logger.warning() << "package already accepted, refusing another one";
        respond(socket, 410);
        return;
    }

    const auto configs = deviceTransfer::openPackage(*m_keys, buffer.mid(bodyStart, contentLength));
    if (!configs) {
        logger.warning() << "package of" << contentLength << "bytes did not open with the current key";
        respond(socket, 403);
        return;
    }

    logger.info() << "package accepted, configs:" << configs->size();
    m_isPackageAccepted = true;
    m_server.close();
    respond(socket, 200);
    emit packageReceived(*configs);
}

void DeviceTransferReceiver::respond(QTcpSocket *socket, int statusCode)
{
    logger.info() << "responding" << statusCode << "to" << peerName(socket);
    m_buffers.remove(socket);
    socket->disconnect(this);
    connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);

    socket->write("HTTP/1.1 " + QByteArray::number(statusCode) + ' ' + reasonPhrase(statusCode)
                  + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    socket->disconnectFromHost();
}
