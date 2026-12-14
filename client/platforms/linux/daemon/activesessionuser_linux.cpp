#include "daemon/activesessionuser.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>

#include "logger.h"

namespace
{
    Logger logger("ActiveSessionUser");

    constexpr const char *LOGIN_SERVICE = "org.freedesktop.login1";
}

QList<uid_t> activeSessionUids()
{
    const QDBusConnection bus = QDBusConnection::systemBus();
    QDBusInterface manager(LOGIN_SERVICE, "/org/freedesktop/login1", "org.freedesktop.login1.Manager", bus);
    const QDBusMessage reply = manager.call("ListSessions");
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        logger.error() << "Failed to list login1 sessions:" << reply.errorMessage();
        return {};
    }

    QList<uid_t> uids;
    const QDBusArgument sessions = reply.arguments().constFirst().value<QDBusArgument>();
    sessions.beginArray();
    while (!sessions.atEnd()) {
        QString id;
        uint uid = 0;
        QString userName;
        QString seat;
        QDBusObjectPath sessionPath;
        sessions.beginStructure();
        sessions >> id >> uid >> userName >> seat >> sessionPath;
        sessions.endStructure();

        if (seat.isEmpty()) {
            continue;
        }

        QDBusInterface session(LOGIN_SERVICE, sessionPath.path(), "org.freedesktop.login1.Session", bus);
        if (session.property("Active").toBool() && !session.property("Remote").toBool()) {
            uids.append(uid);
        }
    }
    sessions.endArray();
    return uids;
}
