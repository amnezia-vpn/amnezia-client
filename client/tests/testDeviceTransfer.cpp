#include <QHostAddress>
#include <QSignalSpy>
#include <QTest>

#include "core/utils/deviceTransfer/deviceTransferCode.h"
#include "core/utils/deviceTransfer/deviceTransferPackage.h"
#include "core/utils/deviceTransfer/deviceTransferReceiver.h"
#include "core/utils/deviceTransfer/deviceTransferSender.h"
#include "core/utils/errorCodes.h"

using namespace amnezia;

class TestDeviceTransfer : public QObject
{
    Q_OBJECT

private:
    static constexpr int networkTimeoutMsecs = 15000;

    deviceTransfer::TransferCode loopbackCode(const DeviceTransferReceiver &receiver)
    {
        deviceTransfer::TransferCode code = receiver.code();
        code.addresses = { QStringLiteral("127.0.0.1") };
        return code;
    }

    ErrorCode sendAndWait(DeviceTransferSender &sender, const deviceTransfer::TransferCode &code,
                          const QByteArray &sealedPackage)
    {
        QSignalSpy finishedSpy(&sender, &DeviceTransferSender::finished);
        sender.send(code, sealedPackage);
        if (finishedSpy.isEmpty() && !finishedSpy.wait(networkTimeoutMsecs)) {
            return ErrorCode::InternalError;
        }
        return finishedSpy.first().first().value<ErrorCode>();
    }

private slots:
    void initTestCase()
    {
        qRegisterMetaType<ErrorCode>();
    }

    void sealedPackageOpensWithReceiverKeys()
    {
        const auto receiverKeys = deviceTransfer::KeyPair::generate();
        QVERIFY(receiverKeys);

        const QStringList configs = { QStringLiteral("vpn://first"), QStringLiteral("vpn://second") };
        const QByteArray sealed = deviceTransfer::sealPackage(receiverKeys->publicKey, configs);
        QVERIFY(!sealed.isEmpty());

        const auto opened = deviceTransfer::openPackage(*receiverKeys, sealed);
        QVERIFY(opened);
        QCOMPARE(*opened, configs);
    }

    void tamperedPackageIsRejected()
    {
        const auto receiverKeys = deviceTransfer::KeyPair::generate();
        QVERIFY(receiverKeys);

        QByteArray sealed = deviceTransfer::sealPackage(receiverKeys->publicKey, { QStringLiteral("vpn://config") });
        sealed[sealed.size() - 20] = static_cast<char>(sealed.at(sealed.size() - 20) ^ 0x01);

        QVERIFY(!deviceTransfer::openPackage(*receiverKeys, sealed));
    }

    void packageSealedToAnotherKeyIsRejected()
    {
        const auto receiverKeys = deviceTransfer::KeyPair::generate();
        const auto otherKeys = deviceTransfer::KeyPair::generate();
        QVERIFY(receiverKeys && otherKeys);

        const QByteArray sealed = deviceTransfer::sealPackage(otherKeys->publicKey, { QStringLiteral("vpn://config") });

        QVERIFY(!deviceTransfer::openPackage(*receiverKeys, sealed));
    }

    void codeSurvivesLinkRoundTrip()
    {
        const auto keys = deviceTransfer::KeyPair::generate();
        QVERIFY(keys);

        deviceTransfer::TransferCode code;
        code.deviceName = QStringLiteral("Living room TV & Co = №1");
        code.addresses = { QStringLiteral("192.168.1.20"), QStringLiteral("10.0.0.5") };
        code.port = 50123;
        code.publicKey = keys->publicKey;

        const auto parsed = deviceTransfer::TransferCode::parse(code.toLink());
        QVERIFY(parsed);
        QCOMPARE(parsed->deviceName, code.deviceName);
        QCOMPARE(parsed->addresses, code.addresses);
        QCOMPARE(parsed->port, code.port);
        QCOMPARE(parsed->publicKey, code.publicKey);
    }

    void invalidCodesAreRejected_data()
    {
        QTest::addColumn<QString>("text");

        const QString key = QString::fromLatin1(
                QByteArray(32, 'k').toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));

        QTest::newRow("vpn key") << QStringLiteral("vpn://AAAA");
        QTest::newRow("other scheme") << QStringLiteral("anoya://receive?v=1&n=tv&a=192.168.1.2&p=5000&k=%1").arg(key);
        QTest::newRow("unknown version") << QStringLiteral("amnezia://receive?v=2&n=tv&a=192.168.1.2&p=5000&k=%1").arg(key);
        QTest::newRow("public address") << QStringLiteral("amnezia://receive?v=1&n=tv&a=8.8.8.8&p=5000&k=%1").arg(key);
        QTest::newRow("loopback address")
                << QStringLiteral("amnezia://receive?v=1&n=tv&a=127.0.0.1&p=5000&k=%1").arg(key);
        QTest::newRow("no port") << QStringLiteral("amnezia://receive?v=1&n=tv&a=192.168.1.2&k=%1").arg(key);
        QTest::newRow("short key") << QStringLiteral("amnezia://receive?v=1&n=tv&a=192.168.1.2&p=5000&k=AAAA");
    }

    void invalidCodesAreRejected()
    {
        QFETCH(QString, text);
        QVERIFY(!deviceTransfer::TransferCode::parse(text));
    }

    void onlyPrivateAddressesAreLan()
    {
        QVERIFY(deviceTransfer::isLanAddress(QHostAddress("10.1.2.3")));
        QVERIFY(deviceTransfer::isLanAddress(QHostAddress("172.16.0.1")));
        QVERIFY(deviceTransfer::isLanAddress(QHostAddress("172.31.255.254")));
        QVERIFY(deviceTransfer::isLanAddress(QHostAddress("192.168.0.10")));
        QVERIFY(!deviceTransfer::isLanAddress(QHostAddress("172.32.0.1")));
        QVERIFY(!deviceTransfer::isLanAddress(QHostAddress("127.0.0.1")));
        QVERIFY(!deviceTransfer::isLanAddress(QHostAddress("169.254.1.1")));
        QVERIFY(!deviceTransfer::isLanAddress(QHostAddress("8.8.8.8")));
    }

    void receiverAcceptsOnePackageAndCloses()
    {
        DeviceTransferReceiver receiver;
        QVERIFY(receiver.start({ QStringLiteral("192.168.1.2") }, QStringLiteral("TV")));
        QSignalSpy receivedSpy(&receiver, &DeviceTransferReceiver::packageReceived);

        const deviceTransfer::TransferCode code = loopbackCode(receiver);
        const QStringList configs = { QStringLiteral("vpn://config") };

        DeviceTransferSender sender;
        QCOMPARE(sendAndWait(sender, code, deviceTransfer::sealPackage(code.publicKey, configs)), ErrorCode::NoError);
        QCOMPARE(receivedSpy.count(), 1);
        QCOMPARE(receivedSpy.first().first().toStringList(), configs);

        QCOMPARE(sendAndWait(sender, code, deviceTransfer::sealPackage(code.publicKey, configs)),
                 ErrorCode::DeviceTransferUnreachableError);
        QCOMPARE(receivedSpy.count(), 1);
    }

    void incomingCheckReachesReceiverAndKeepsItOpen()
    {
        DeviceTransferReceiver receiver;
        QVERIFY(receiver.start({ QStringLiteral("127.0.0.1") }, QStringLiteral("TV")));
        QSignalSpy checkedSpy(&receiver, &DeviceTransferReceiver::incomingConnectionsChecked);

        QVERIFY(receiver.checkIncomingConnections());
        QVERIFY(checkedSpy.wait(5000));
        QCOMPARE(checkedSpy.first().first().toBool(), true);

        const deviceTransfer::TransferCode code = receiver.code();
        DeviceTransferSender sender;
        QCOMPARE(sendAndWait(sender, code,
                             deviceTransfer::sealPackage(code.publicKey, { QStringLiteral("vpn://config") })),
                 ErrorCode::NoError);
    }

    void packageForOldCodeIsRefusedAndCurrentCodeStillWorks()
    {
        const auto oldKeys = deviceTransfer::KeyPair::generate();
        QVERIFY(oldKeys);

        DeviceTransferReceiver receiver;
        QVERIFY(receiver.start({ QStringLiteral("192.168.1.2") }, QStringLiteral("TV")));
        QSignalSpy receivedSpy(&receiver, &DeviceTransferReceiver::packageReceived);

        const deviceTransfer::TransferCode code = loopbackCode(receiver);
        const QStringList configs = { QStringLiteral("vpn://config") };

        DeviceTransferSender sender;
        QCOMPARE(sendAndWait(sender, code, deviceTransfer::sealPackage(oldKeys->publicKey, configs)),
                 ErrorCode::DeviceTransferRefusedError);
        QCOMPARE(receivedSpy.count(), 0);

        QCOMPARE(sendAndWait(sender, code, deviceTransfer::sealPackage(code.publicKey, configs)), ErrorCode::NoError);
        QCOMPARE(receivedSpy.count(), 1);
    }
};

QTEST_MAIN(TestDeviceTransfer)
#include "testDeviceTransfer.moc"
