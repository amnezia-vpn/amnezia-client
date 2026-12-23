#ifndef IOSLOCALNETWORK_H
#define IOSLOCALNETWORK_H

#include <functional>

#include <QString>

namespace iosLocalNetwork
{
    void checkAccess(const QString &host, quint16 port, std::function<void(bool isDenied)> onResult);
    void openSettings();
}

#endif // IOSLOCALNETWORK_H
