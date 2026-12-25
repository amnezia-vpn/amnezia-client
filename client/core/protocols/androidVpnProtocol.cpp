#include "androidVpnProtocol.h"

#include "core/protocols/protocolUtils.h"
#include "core/utils/constants/configKeys.h"
#include "core/utils/serialization/serialization.h"
#include "platforms/android/android_controller.h"


AndroidVpnProtocol::AndroidVpnProtocol(const QJsonObject &configuration, QObject* parent)
    : VpnProtocol(configuration, parent)
{ }

ErrorCode AndroidVpnProtocol::start()
{
    qDebug() << "AndroidVpnProtocol::start()";

    QJsonObject vpnConfig = m_rawConfig;
    for (const Proto proto : { Proto::Xray, Proto::SSXray }) {
        const QString protoKey = ProtocolUtils::key_proto_config_data(proto);
        QJsonObject protoConfig = vpnConfig.value(protoKey).toObject();
        if (protoConfig.contains(configKey::config)) {
            protoConfig[configKey::config] =
                    serialization::outbounds::FlattenServerSettings(protoConfig.value(configKey::config).toString());
            vpnConfig[protoKey] = protoConfig;
        }
    }

    return AndroidController::instance()->start(vpnConfig);
}

void AndroidVpnProtocol::stop()
{
    qDebug() << "AndroidVpnProtocol::stop()";
    setConnectionState(Vpn::ConnectionState::Disconnecting);
    AndroidController::instance()->stop();
}
