#ifndef OPENVPNPROTOCOL_H
#define OPENVPNPROTOCOL_H

#include <QObject>
#include <QString>
#include <QTimer>

#include "core/utils/managementServer.h"
#include "vpnProtocol.h"

#include "core/utils/ipcClient.h"

class OpenVpnProtocol : public VpnProtocol
{
    Q_OBJECT

public:
    explicit OpenVpnProtocol(const QJsonObject& configuration, QObject* parent = nullptr);
    virtual ~OpenVpnProtocol() override;

    ErrorCode start() override;
    void stop() override
    {
        stop(Cleanup::Disconnect);
    }
    void stopForReconnect() override
    {
        stop(Cleanup::Restart);
    }

    ErrorCode prepare() override;
    static QString defaultConfigFileName();
    static QString defaultConfigPath();

protected slots:
    void onReadyReadDataFromManagementServer();

private:
    enum class Cleanup {
        Disconnect,
        Restart
    };
    void stop(Cleanup reason);
    void cleanupResources(Cleanup reason);
    bool killSwitchEnabled() const;
    virtual void disableKillSwitch();
    QString configPath() const;
    bool openVpnProcessIsRunning() const;
    bool sendTermSignal();
    void readOpenVpnConfiguration(const QJsonObject &configuration);
    void disconnectFromManagementServer();
    void killOpenVpnProcess();
    void sendByteCount();
    void sendInitialData();
    void sendManagementCommand(const QString& command);

    const QString m_managementHost = "127.0.0.1";
    const unsigned int m_managementPort = 57775;

    ManagementServer m_managementServer;
    QString m_configFileName;
    QJsonObject m_configData;
    QTemporaryFile m_configFile;

    uint selectMgmtPort();

private:
    void updateRouteGateway(QString line);
    void updateVpnGateway(const QString &line);

    QSharedPointer<IpcProcessInterfaceReplica> m_openVpnProcess;
};

#endif // OPENVPNPROTOCOL_H
