#include "deviceTransferSender.h"

#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

#include "logger.h"

namespace
{
    Logger logger("DeviceTransferSender");

    constexpr int transferTimeoutMsecs = 10000;
    constexpr int httpOk = 200;
    constexpr int httpForbidden = 403;
    constexpr int httpGone = 410;
}

DeviceTransferSender::DeviceTransferSender(QObject *parent) : QObject(parent)
{
    m_networkManager.setProxy(QNetworkProxy::NoProxy);
}

void DeviceTransferSender::send(const deviceTransfer::TransferCode &code, const QByteArray &sealedPackage)
{
    cancel();
    m_isRefused = false;
    m_isRejected = false;
    m_elapsedTimer.start();
    logger.info() << "sending" << QString::number(sealedPackage.size()) << "bytes to port" << code.port << "addresses"
                  << code.addresses;

    for (const QString &address : code.addresses) {
        QUrl url;
        url.setScheme(QStringLiteral("http"));
        url.setHost(address);
        url.setPort(code.port);
        url.setPath(QStringLiteral("/transfer"));

        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/octet-stream"));
        request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
        request.setTransferTimeout(transferTimeoutMsecs);

        QNetworkReply *reply = m_networkManager.post(request, sealedPackage);
        m_replies.append(reply);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() { handleReplyFinished(reply); });
    }

    if (m_replies.isEmpty()) {
        logger.error() << "no addresses to send to";
        emit finished(amnezia::ErrorCode::DeviceTransferUnreachableError);
    }
}

void DeviceTransferSender::cancel()
{
    const auto replies = m_replies;
    m_replies.clear();
    if (!replies.isEmpty()) {
        logger.info() << "cancelling" << replies.size() << "pending requests";
    }
    for (QNetworkReply *reply : replies) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void DeviceTransferSender::handleReplyFinished(QNetworkReply *reply)
{
    if (!m_replies.removeOne(reply)) {
        return;
    }
    reply->deleteLater();

    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    logger.info() << reply->url().host() << "replied after" << QString::number(m_elapsedTimer.elapsed())
                  << "ms, http status" << QString::number(statusCode) << "error" << reply->error()
                  << reply->errorString();

    if (statusCode == httpOk) {
        cancel();
        logger.info() << "package delivered to" << reply->url().host();
        emit finished(amnezia::ErrorCode::NoError);
        return;
    }

    if (statusCode == httpForbidden || statusCode == httpGone) {
        m_isRefused = true;
    } else if (reply->error() == QNetworkReply::RemoteHostClosedError) {
        m_isRejected = true;
    }

    if (m_replies.isEmpty()) {
        const amnezia::ErrorCode errorCode = m_isRefused ? amnezia::ErrorCode::DeviceTransferRefusedError
                : m_isRejected                           ? amnezia::ErrorCode::DeviceTransferRejectedError
                                                         : amnezia::ErrorCode::DeviceTransferUnreachableError;
        logger.warning() << "all addresses failed, error" << QString::number(static_cast<int>(errorCode));
        emit finished(errorCode);
    }
}
