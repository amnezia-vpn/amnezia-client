#include "iosLocalNetwork.h"

#include <QByteArray>

#import <Network/Network.h>
#import <UIKit/UIKit.h>

namespace
{
    constexpr int64_t kCheckTimeoutMsecs = 3000;
}

void iosLocalNetwork::checkAccess(const QString &host, quint16 port, std::function<void(bool isDenied)> onResult)
{
    nw_endpoint_t endpoint = nw_endpoint_create_host(host.toUtf8().constData(), QByteArray::number(port).constData());
    nw_parameters_t parameters =
            nw_parameters_create_secure_tcp(NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    nw_connection_t connection = nw_connection_create(endpoint, parameters);

    __block bool isFinished = false;
    void (^finish)(bool) = ^(bool isDenied) {
        if (isFinished) {
            return;
        }
        isFinished = true;
        nw_connection_cancel(connection);
        onResult(isDenied);
    };

    nw_connection_set_queue(connection, dispatch_get_main_queue());
    nw_connection_set_state_changed_handler(connection, ^(nw_connection_state_t state, nw_error_t) {
        if (state == nw_connection_state_ready) {
            finish(false);
        } else if (state == nw_connection_state_waiting || state == nw_connection_state_failed) {
            nw_path_t path = nw_connection_copy_current_path(connection);
            finish(path && nw_path_get_unsatisfied_reason(path) == nw_path_unsatisfied_reason_local_network_denied);
        }
    });
    nw_connection_start(connection);

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, kCheckTimeoutMsecs * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        finish(false);
    });
}

void iosLocalNetwork::openSettings()
{
    NSURL *url = [NSURL URLWithString:UIApplicationOpenSettingsURLString];
    [UIApplication.sharedApplication openURL:url options:@{ } completionHandler:nil];
}
