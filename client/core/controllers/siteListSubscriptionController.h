#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantMap>

#include "core/utils/routeModes.h"

class SecureAppSettingsRepository;
class QNetworkAccessManager;
class QNetworkReply;

class SiteListSubscriptionController : public QObject
{
    Q_OBJECT

public:
    explicit SiteListSubscriptionController(SecureAppSettingsRepository *settings, QObject *parent = nullptr,
                                            QNetworkAccessManager *network = nullptr);

    QVariantMap status() const;
    void refresh(const QString &source);
    void confirm();
    void discard();
    void unsubscribe();
    void setAutomatic(bool enabled);
    void checkForUpdates();

signals:
    void changed();

private:
    void reset();
    void download(const QUrl &url, bool automatic);
    void finish(QNetworkReply *reply, const QUrl &url, bool automatic);
    void save(const QVariantMap &subscription);
    void fail(const QString &message);

    SecureAppSettingsRepository *m_settings;
    QNetworkAccessManager *m_network;
    QNetworkReply *m_reply = nullptr;
    amnezia::RouteMode m_mode;
    QVariantMap m_current;
    QVariantMap m_pending;
    QString m_error;
    QTimer m_timer;
};
