#include "peerauthorization.h"

#include <QString>

#include <optional>

#include "activesessionuser.h"
#include "daemonsocket.h"
#include "logger.h"

namespace
{
    Logger logger("PeerAuthorization");
}

bool isAuthorizedPeer(qintptr socketDescriptor)
{
    const std::optional<uid_t> uid = DaemonSocket::peerUid(socketDescriptor);
    if (uid && (*uid == 0 || activeSessionUids().contains(*uid))) {
        return true;
    }

    logger.warning() << "Rejected connection from uid" << (uid ? QString::number(*uid) : QString("unknown"));
    return false;
}
