#include <QFile>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QTest>

#include <optional>

#include "daemon/daemonsocket.h"
#include "ipc.h"

#include <sys/stat.h>
#include <unistd.h>

class TestDaemonSocket : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;

    QString makeDirectory(const QString &name, mode_t mode)
    {
        const QString path = m_tmp.filePath(name);
        if (mkdir(path.toLocal8Bit().constData(), 0700) != 0 || chmod(path.toLocal8Bit().constData(), mode) != 0) {
            return QString();
        }
        return path;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_tmp.isValid());
    }

    void pathIsInsideDirectory()
    {
        QCOMPARE(DaemonSocket::directoryPath(), QString("/var/run/amneziavpn"));
        QCOMPARE(DaemonSocket::path(), QString("/var/run/amneziavpn/daemon.socket"));
    }

    void ipcSocketsAreInsideDirectory()
    {
        QCOMPARE(amnezia::getIpcServiceUrl(), QString("/var/run/amneziavpn/local:AmneziaVpnIpcInterface"));
        QCOMPARE(amnezia::getIpcProcessUrl(3), QString("/var/run/amneziavpn/local:AmneziaVpnIpcInterface_3"));
    }

    void ownedDirectoryWithoutSharedWriteIsTrusted()
    {
        const QString dir = makeDirectory("owned", 0755);
        QVERIFY(!dir.isEmpty());
        QVERIFY(DaemonSocket::isTrustedDirectory(dir, getuid()));
    }

    void groupWritableDirectoryIsNotTrusted()
    {
        const QString dir = makeDirectory("groupWritable", 0775);
        QVERIFY(!dir.isEmpty());
        QVERIFY(!DaemonSocket::isTrustedDirectory(dir, getuid()));
    }

    void worldWritableDirectoryIsNotTrusted()
    {
        const QString dir = makeDirectory("worldWritable", 0777);
        QVERIFY(!dir.isEmpty());
        QVERIFY(!DaemonSocket::isTrustedDirectory(dir, getuid()));
    }

    void foreignOwnerIsNotTrusted()
    {
        const QString dir = makeDirectory("foreign", 0755);
        QVERIFY(!dir.isEmpty());
        QVERIFY(!DaemonSocket::isTrustedDirectory(dir, getuid() + 1));
    }

    void symlinkIsNotTrusted()
    {
        const QString dir = makeDirectory("linkTarget", 0755);
        QVERIFY(!dir.isEmpty());
        const QString link = m_tmp.filePath("link");
        QVERIFY(QFile::link(dir, link));
        QVERIFY(!DaemonSocket::isTrustedDirectory(link, getuid()));
    }

    void missingPathIsNotTrusted()
    {
        QVERIFY(!DaemonSocket::isTrustedDirectory(m_tmp.filePath("absent"), getuid()));
    }

    void regularFileIsNotTrusted()
    {
        QFile file(m_tmp.filePath("file"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(!DaemonSocket::isTrustedDirectory(file.fileName(), getuid()));
    }

    void peerUidOfLocalConnectionIsOwnUid()
    {
        QLocalServer server;
        QVERIFY(server.listen(m_tmp.filePath("peer.socket")));

        QLocalSocket client;
        client.connectToServer(server.fullServerName());
        QVERIFY(client.waitForConnected(3000));
        QVERIFY(server.waitForNewConnection(3000));
        QLocalSocket *accepted = server.nextPendingConnection();
        QVERIFY(accepted);

        QCOMPARE(DaemonSocket::peerUid(client.socketDescriptor()), std::optional<uid_t>(getuid()));
        QCOMPARE(DaemonSocket::peerUid(accepted->socketDescriptor()), std::optional<uid_t>(getuid()));
    }

    void peerUidOfInvalidDescriptorIsEmpty()
    {
        QVERIFY(!DaemonSocket::peerUid(-1).has_value());
    }

    void staleFileIsRemoved()
    {
        QFile file(m_tmp.filePath("staleFile"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(DaemonSocket::removeStaleEntry(file.fileName()));
        QVERIFY(!QFileInfo::exists(file.fileName()));
    }

    void staleNonEmptyDirectoryIsMovedAway()
    {
        const QString dir = makeDirectory("staleDirectory", 0755);
        QVERIFY(!dir.isEmpty());
        QFile file(dir + "/content");
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(DaemonSocket::removeStaleEntry(dir));
        QVERIFY(!QFileInfo::exists(dir));
    }

    void missingEntryNeedsNoRemoval()
    {
        QVERIFY(DaemonSocket::removeStaleEntry(m_tmp.filePath("neverExisted")));
    }
};

QTEST_MAIN(TestDaemonSocket)
#include "testDaemonSocket.moc"
