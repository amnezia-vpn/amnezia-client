#ifndef DAEMONSOCKET_H
#define DAEMONSOCKET_H

#include <QString>
#include <QtGlobal>

#ifndef Q_OS_WIN
#include <optional>
#include <sys/types.h>
#endif

namespace DaemonSocket
{
    QString path();

#ifndef Q_OS_WIN
    QString directoryPath();
    std::optional<uid_t> peerUid(qintptr socketDescriptor);
    bool isTrustedDirectory(const QString &path, uid_t owner);
    bool removeStaleEntry(const QString &path);
#endif
}

#endif // DAEMONSOCKET_H
