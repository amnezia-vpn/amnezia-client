#include <QEventLoop>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTimer>

#include "core/utils/managementServer.h"

class TestManagementServer : public QObject
{
    Q_OBJECT

private slots:
    void disconnectDuringCommand()
    {
        ManagementServer server;
        QTcpSocket peer;
        QVERIFY(server.start("127.0.0.1", 0));
        auto *listener = server.findChild<QTcpServer *>();
        QVERIFY(listener);

        bool closed = false;
        connect(&server, &ManagementServer::readyRead, this, [&] {
            QCOMPARE(server.readLine(), QStringLiteral("PUSH_REPLY\n"));
            QEventLoop loop;
            connect(server.socket(), &QObject::destroyed, &loop, &QEventLoop::quit);
            QTimer::singleShot(0, &peer, &QTcpSocket::disconnectFromHost);
            QTimer::singleShot(1000, &loop, &QEventLoop::quit);
            loop.exec();
            closed = !server.isOpen();
        });
        peer.connectToHost(QHostAddress::LocalHost, listener->serverPort());
        QVERIFY(peer.waitForConnected());
        QCOMPARE(peer.write("PUSH_REPLY\n"), 11);
        QTRY_VERIFY(closed);
    }
};

QTEST_GUILESS_MAIN(TestManagementServer)
#include "testManagementServer.moc"
