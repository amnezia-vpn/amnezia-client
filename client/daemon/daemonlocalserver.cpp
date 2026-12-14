/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "daemonlocalserver.h"

#include <QFile>
#include <QFileInfo>
#include <QLocalSocket>

#include "daemonlocalserverconnection.h"
#include "daemonsocket.h"
#include "leakdetector.h"
#include "logger.h"

#ifndef Q_OS_WIN
#  include <optional>
#  include <sys/stat.h>
#  include <sys/types.h>
#  include <unistd.h>

#  include "activesessionuser.h"
#endif

namespace {
Logger logger("DaemonLocalServer");

#ifndef Q_OS_WIN
constexpr mode_t SOCKET_DIRECTORY_MODE =
    S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH;
#endif
}  // namespace

DaemonLocalServer::DaemonLocalServer(QObject* parent) : QObject(parent) {
  MZ_COUNT_CTOR(DaemonLocalServer);
}

DaemonLocalServer::~DaemonLocalServer() { MZ_COUNT_DTOR(DaemonLocalServer); }

bool DaemonLocalServer::initialize() {
#ifndef Q_OS_WIN
  if (!prepareSocketDirectory()) {
    logger.error() << "Daemon socket directory is not trusted";
    return false;
  }
#endif

  m_server.setSocketOptions(QLocalServer::WorldAccessOption);

  QString path = DaemonSocket::path();
  logger.debug() << "Server path:" << path;

#ifdef Q_OS_WIN
  if (QFileInfo::exists(path)) {
    QFile::remove(path);
  }
#else
  if (!DaemonSocket::removeStaleEntry(path)) {
    logger.error() << "Failed to remove the stale daemon socket";
    return false;
  }
#endif

  if (!m_server.listen(path)) {
    logger.error() << "Failed to listen the daemon path";
    return false;
  }

  connect(&m_server, &QLocalServer::newConnection, [&] {
    logger.debug() << "New connection received";

    if (!m_server.hasPendingConnections()) {
      return;
    }

    QLocalSocket* socket = m_server.nextPendingConnection();
    Q_ASSERT(socket);

#ifndef Q_OS_WIN
    const std::optional<uid_t> uid =
        DaemonSocket::peerUid(socket->socketDescriptor());
    if (!uid || (*uid != 0 && !activeSessionUids().contains(*uid))) {
      logger.warning() << "Rejected daemon connection from uid"
                       << (uid ? QString::number(*uid) : QString("unknown"));
      socket->abort();
      socket->deleteLater();
      return;
    }
#endif

    DaemonLocalServerConnection* connection =
        new DaemonLocalServerConnection(&m_server, socket);
    connect(socket, &QLocalSocket::disconnected, connection,
            &DaemonLocalServerConnection::deleteLater);
  });

  return true;
}

#ifndef Q_OS_WIN
bool DaemonLocalServer::prepareSocketDirectory() const {
  const QString directory = DaemonSocket::directoryPath();
  const QByteArray directoryName = QFile::encodeName(directory);

  struct stat info {};
  const bool exists = lstat(directoryName.constData(), &info) == 0;
  if (exists && !S_ISDIR(info.st_mode) &&
      unlink(directoryName.constData()) != 0) {
    logger.error() << "Failed to remove" << directory;
    return false;
  }

  if ((!exists || !S_ISDIR(info.st_mode)) &&
      mkdir(directoryName.constData(), SOCKET_DIRECTORY_MODE) != 0) {
    logger.error() << "Failed to create" << directory;
    return false;
  }

  if (chown(directoryName.constData(), 0, 0) != 0) {
    logger.error() << "Failed to set the owner of" << directory;
    return false;
  }

  if (chmod(directoryName.constData(), SOCKET_DIRECTORY_MODE) != 0) {
    logger.error() << "Failed to set the permissions of" << directory;
    return false;
  }

  return DaemonSocket::isTrustedDirectory(directory, 0);
}
#endif
