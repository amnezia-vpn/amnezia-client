#include "daemonsocket.h"

#ifndef Q_OS_WIN
#include <QFile>
#include <QFileInfo>
#include <QUuid>

#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef Q_OS_WIN
QString DaemonSocket::path()
{
    return QStringLiteral("\\\\.\\pipe\\amneziavpn");
}
#else
QString DaemonSocket::directoryPath()
{
    return QStringLiteral("/var/run/amneziavpn");
}

QString DaemonSocket::path()
{
    return directoryPath() + QStringLiteral("/daemon.socket");
}

std::optional<uid_t> DaemonSocket::peerUid(qintptr socketDescriptor)
{
    const int descriptor = static_cast<int>(socketDescriptor);
#ifdef Q_OS_LINUX
    ucred credentials {};
    socklen_t length = sizeof(credentials);
    if (getsockopt(descriptor, SOL_SOCKET, SO_PEERCRED, &credentials, &length) != 0) {
        return std::nullopt;
    }
    return credentials.uid;
#else
    uid_t uid = 0;
    gid_t gid = 0;
    if (getpeereid(descriptor, &uid, &gid) != 0) {
        return std::nullopt;
    }
    return uid;
#endif
}

bool DaemonSocket::isTrustedDirectory(const QString &path, uid_t owner)
{
    struct stat info {};
    if (lstat(QFile::encodeName(path).constData(), &info) != 0) {
        return false;
    }
    return S_ISDIR(info.st_mode) && info.st_uid == owner && (info.st_mode & (S_IWGRP | S_IWOTH)) == 0;
}

bool DaemonSocket::removeStaleEntry(const QString &path)
{
    const QFileInfo entry(path);
    if (!entry.exists() && !entry.isSymLink()) {
        return true;
    }
    if (QFile::remove(path)) {
        return true;
    }
    return QFile::rename(path, path + QLatin1Char('.') + QUuid::createUuid().toString(QUuid::WithoutBraces));
}
#endif
