#include "siteListSubscriptionController.h"

#include <QDateTime>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSet>
#include <QUrl>
#include <utility>

#include "core/repositories/secureAppSettingsRepository.h"

namespace
{
    constexpr qint64 maxBytes = 4 * 1024 * 1024;
    constexpr int maxPrefixes = 50000;
    constexpr int reviewChangePercent = 25;
    constexpr int updateIntervalSeconds = 24 * 60 * 60;

    QUrl sourceUrl(const QString &source)
    {
        QUrl url(source.trimmed(), QUrl::StrictMode);
        if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty() || !url.userInfo().isEmpty()
            || url.hasFragment() || url.hasQuery()) {
            return { };
        }

        if (url.host() == "github.com") {
            auto parts = url.path().split('/', Qt::SkipEmptyParts);
            if (parts.size() >= 5 && parts.at(2) == "blob") {
                parts.removeAt(2);
                url.setHost("raw.githubusercontent.com");
                url.setPath("/" + parts.join('/'));
            }
        }
        return url;
    }

    QSet<QString> parsePrefixes(const QByteArray &data)
    {
        const auto rows = QJsonDocument::fromJson(data).array();
        if (rows.isEmpty() || rows.size() > maxPrefixes) {
            return { };
        }

        QSet<QString> prefixes;
        for (const auto &entry : rows) {
            const auto row = entry.toObject();
            const auto ip = row.value("ip");
            const auto ips = row.value("ips");
            if ((!ip.isUndefined() && (!ip.isString() || !ip.toString().isEmpty()))
                || (!ips.isUndefined() && (!ips.isArray() || !ips.toArray().isEmpty()))) {
                return { };
            }
            const QString value = row.value("hostname").toString();
            const auto [address, bits] = QHostAddress::parseSubnet(value);
            if (address.protocol() != QAbstractSocket::IPv4Protocol || bits <= 0 || bits > 32) {
                return { };
            }
            const QString host = address.toString();
            if (value != host + "/" + QString::number(bits) && !(bits == 32 && value == host)) {
                return { };
            }
            if (bits == 32) {
                if (prefixes.contains(host)) {
                    continue;
                }
                prefixes.remove(host + "/32");
            }
            prefixes.insert(value);
        }
        return prefixes;
    }

    quint64 addressCount(const QSet<QString> &prefixes)
    {
        quint64 count = 0;
        for (const auto &prefix : prefixes) {
            const auto bits = prefix.contains('/') ? prefix.section('/', 1).toInt() : 32;
            if (bits < 1 || bits > 32) {
                return quint64(1) << 32;
            }
            count += quint64(1) << (32 - bits);
        }
        return count;
    }
}

SiteListSubscriptionController::SiteListSubscriptionController(SecureAppSettingsRepository *settings, QObject *parent,
                                                               QNetworkAccessManager *network)
    : QObject(parent), m_settings(settings), m_network(network)
{
    connect(settings, &SecureAppSettingsRepository::routeModeChanged, this, &SiteListSubscriptionController::reset);
    connect(settings, &SecureAppSettingsRepository::settingsCleared, this, &SiteListSubscriptionController::reset);
    connect(settings, &SecureAppSettingsRepository::sitesSplitTunnelingEnabledChanged, this,
            &SiteListSubscriptionController::checkForUpdates);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &SiteListSubscriptionController::checkForUpdates);
    reset();
}

void SiteListSubscriptionController::reset()
{
    m_timer.stop();
    if (auto *reply = std::exchange(m_reply, nullptr)) {
        reply->abort();
    }
    m_mode = m_settings->routeMode();
    m_current = m_settings->siteSubscription(m_mode);
    m_pending.clear();
    m_error.clear();
    emit changed();
    m_timer.start(0);
}

QVariantMap SiteListSubscriptionController::status() const
{
    const auto &display = m_pending.isEmpty() ? m_current : m_pending;
    return { { "url", m_current.value("url").toString() },
             { "automatic", m_current.value("automatic").toBool() },
             { "checked", m_current.value("checked").toDateTime().toLocalTime() },
             { "count", display.value("prefixes").toStringList().size() },
             { "added", display.value("added").toInt() },
             { "removed", display.value("removed").toInt() },
             { "preview", m_pending.value("url").toString() },
             { "busy", m_reply != nullptr },
             { "error", m_error } };
}

void SiteListSubscriptionController::checkForUpdates()
{
    m_timer.stop();
    if (!m_current.value("automatic").toBool() || !m_settings->isSitesSplitTunnelingEnabled() || m_reply
        || !m_pending.isEmpty()) {
        return;
    }
    const auto checked = m_current.value("checked").toDateTime();
    const auto elapsed = checked.secsTo(QDateTime::currentDateTimeUtc());
    if (checked.isValid() && elapsed >= 0 && elapsed < updateIntervalSeconds) {
        m_timer.start((updateIntervalSeconds - elapsed) * 1000);
        return;
    }
    download(sourceUrl(m_current.value("url").toString()), true);
}

void SiteListSubscriptionController::refresh(const QString &source)
{
    if (!m_reply && m_pending.isEmpty()) {
        download(sourceUrl(source), false);
    }
}

void SiteListSubscriptionController::download(const QUrl &url, bool automatic)
{
    if (!url.isValid() || m_mode == amnezia::RouteMode::VpnAllSites) {
        fail(tr("Enter a direct HTTPS link to a public JSON file."));
        return;
    }
    m_timer.stop();
    m_error.clear();
    QNetworkRequest request(url);
    request.setTransferTimeout(20000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setMaximumRedirectsAllowed(4);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    if (url == m_current.value("url").toUrl() && !m_current.value("etag").toByteArray().isEmpty()) {
        request.setRawHeader("If-None-Match", m_current.value("etag").toByteArray());
    }

    if (!m_network) {
        m_network = new QNetworkAccessManager(this);
    }
    auto *reply = m_network->get(request);
    m_reply = reply;
    reply->setReadBufferSize(maxBytes + 1);
    connect(reply, &QNetworkReply::readyRead, reply, [reply]() {
        if (reply->bytesAvailable() > maxBytes) {
            reply->abort();
        }
    });
    QTimer::singleShot(45000, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, automatic]() {
        reply->deleteLater();
        if (reply == m_reply) {
            m_reply = nullptr;
            finish(reply, url, automatic);
        }
    });
    emit changed();
}

void SiteListSubscriptionController::finish(QNetworkReply *reply, const QUrl &url, bool automatic)
{
    if (automatic && !m_settings->isSitesSplitTunnelingEnabled()) {
        emit changed();
        return;
    }
    const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool unchanged = code == 304 && reply->request().hasRawHeader("If-None-Match");
    if (reply->error() != QNetworkReply::NoError || (code != 200 && !unchanged) || reply->bytesAvailable() > maxBytes) {
        fail(tr("Could not download the list. Check the link and connection."));
        return;
    }

    const auto now = QDateTime::currentDateTimeUtc();
    if (unchanged) {
        auto current = m_current;
        current.insert("checked", now);
        save(current);
        return;
    }

    const auto next = parsePrefixes(reply->readAll());
    if (next.isEmpty() || addressCount(next) >= (quint64(1) << 32)) {
        fail(tr("Expected a non-empty Amnezia JSON list of IPv4 addresses or subnets."));
        return;
    }

    const auto previous = m_current.value("prefixes").toStringList();
    const QSet<QString> old(previous.cbegin(), previous.cend());
    const auto added = next - old;
    const auto removed = old - next;
    const bool newSource = url != m_current.value("url").toUrl();
    const bool largeChange = (added.size() + removed.size()) * 100 > old.size() * reviewChangePercent
            || (addressCount(added) + addressCount(removed)) * 100 > addressCount(old) * reviewChangePercent;
    if (automatic && largeChange) {
        fail(tr("Large list change. Refresh manually to review it."));
        return;
    }

    QVariantMap candidate { { "url", url.toString(QUrl::FullyEncoded) },
                            { "prefixes", QStringList(next.cbegin(), next.cend()) },
                            { "etag", reply->rawHeader("ETag") },
                            { "checked", now },
                            { "automatic", !newSource && m_current.value("automatic").toBool() },
                            { "added", added.size() },
                            { "removed", removed.size() } };
    if (newSource || largeChange) {
        m_pending = candidate;
        emit changed();
    } else {
        save(candidate);
    }
}

void SiteListSubscriptionController::fail(const QString &message)
{
    m_error = message;
    if (m_current.value("automatic").toBool() && m_settings->isSitesSplitTunnelingEnabled()) {
        m_timer.start(60 * 60 * 1000);
    }
    emit changed();
}

void SiteListSubscriptionController::save(const QVariantMap &subscription)
{
    m_settings->setSiteSubscription(m_mode, subscription);
    m_current = subscription;
    discard();
}

void SiteListSubscriptionController::confirm()
{
    if (!m_pending.isEmpty()) {
        save(m_pending);
    }
}

void SiteListSubscriptionController::discard()
{
    m_pending.clear();
    m_error.clear();
    emit changed();
    checkForUpdates();
}

void SiteListSubscriptionController::unsubscribe()
{
    m_settings->setSiteSubscription(m_mode, { });
    reset();
}

void SiteListSubscriptionController::setAutomatic(bool enabled)
{
    if (!m_current.isEmpty() && !m_reply && m_pending.isEmpty()) {
        auto current = m_current;
        current.insert("automatic", enabled);
        save(current);
    }
}
