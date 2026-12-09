#include <QRegularExpression>
#include <QTest>

#include <libssh/libssh.h>

#include "core/utils/commonStructs.h"
#include "core/utils/errorCodes.h"
#include "core/utils/selfhosted/sshClient.h"
#include "utils/testUtils.h"

using namespace amnezia;
using namespace amnezia::test;

class TestSshHostKey : public QObject
{
    Q_OBJECT

private:
    ServerCredentials m_credentials;
    QString m_serverHostKey;

    static ErrorCode connectToServer(const ServerCredentials &credentials)
    {
        libssh::Client client;
        const ErrorCode errorCode = client.connectToHost(credentials);
        client.disconnectFromHost();
        return errorCode;
    }

    ServerCredentials credentialsWithHostKey(const QString &hostKey) const
    {
        ServerCredentials credentials = m_credentials;
        credentials.hostKey = hostKey;
        return credentials;
    }

    static QString forgedHostKey(const QString &type)
    {
        return type + " SHA256:" + QString(43, 'A');
    }

    static QString unauthorizedPrivateKey()
    {
        ssh_key key = nullptr;
        char *base64 = nullptr;
        QString privateKey;
        if (ssh_pki_generate(SSH_KEYTYPE_ED25519, 0, &key) == SSH_OK
            && ssh_pki_export_privkey_base64(key, nullptr, nullptr, nullptr, &base64) == SSH_OK) {
            privateKey = QString::fromUtf8(base64);
        }
        ssh_string_free_char(base64);
        ssh_key_free(key);
        return privateKey;
    }

    static QString keyTypeOf(const QString &hostKey)
    {
        return hostKey.section(' ', 0, 0);
    }

    void addSecretDataRows() const
    {
        QTest::addColumn<QString>("secretData");

        QTest::newRow("password") << m_credentials.secretData;
        QTest::newRow("wrong password") << m_credentials.secretData + "-wrong";
        QTest::newRow("private key") << unauthorizedPrivateKey();
    }

private slots:
    void initTestCase()
    {
        m_credentials.hostName = getEnvValue("SELF_HOSTED_SERVER_HOST_NAME");
        m_credentials.userName = getEnvValue("SELF_HOSTED_SERVER_USER_NAME");
        m_credentials.secretData = getEnvValue("SELF_HOSTED_SERVER_PASSWORD");
        m_credentials.port = getEnvValue("SELF_HOSTED_SERVER_SSH_PORT").toInt();

        logEnvValueState("SELF_HOSTED_SERVER_HOST_NAME");
        logEnvValueState("SELF_HOSTED_SERVER_USER_NAME");
        logEnvValueState("SELF_HOSTED_SERVER_PASSWORD");
        logEnvValueState("SELF_HOSTED_SERVER_SSH_PORT");

        if (m_credentials.hostName.isEmpty() || m_credentials.userName.isEmpty() || m_credentials.secretData.isEmpty()) {
            QSKIP("Set SELF_HOSTED_SERVER_HOST_NAME, SELF_HOSTED_SERVER_USER_NAME, SELF_HOSTED_SERVER_PASSWORD");
        }

        ssh_init();

        QCOMPARE(connectToServer(credentialsWithHostKey(QString())), ErrorCode::SshHostKeyUnknownError);
        m_serverHostKey = libssh::Client::lastHostKeyRejection().seenHostKey;
        qInfo() << "Server host key:" << m_serverHostKey;
        QVERIFY(!m_serverHostKey.isEmpty());
    }

    void cleanupTestCase()
    {
        ssh_finalize();
    }

    void unknownHostKeyIsRejectedBeforeAuthentication_data()
    {
        addSecretDataRows();
    }

    void unknownHostKeyIsRejectedBeforeAuthentication()
    {
        QFETCH(QString, secretData);
        QVERIFY(!secretData.isEmpty());

        ServerCredentials credentials = credentialsWithHostKey(QString());
        credentials.secretData = secretData;

        QCOMPARE(connectToServer(credentials), ErrorCode::SshHostKeyUnknownError);

        const libssh::HostKeyRejection rejection = libssh::Client::lastHostKeyRejection();
        QCOMPARE(rejection.hostName, m_credentials.hostName);
        QCOMPARE(rejection.port, m_credentials.port);
        QVERIFY(rejection.pinnedHostKey.isEmpty());
        QCOMPARE(rejection.seenHostKey, m_serverHostKey);
        QVERIFY(QRegularExpression(R"(^\S+ SHA256:[A-Za-z0-9+/]{43}$)").match(rejection.seenHostKey).hasMatch());
    }

    void trustedHostKeyConnects()
    {
        QCOMPARE(connectToServer(credentialsWithHostKey(m_serverHostKey)), ErrorCode::NoError);
    }

    void wrongPasswordReachesAuthenticationWithTrustedHostKey()
    {
        ServerCredentials credentials = credentialsWithHostKey(m_serverHostKey);
        credentials.secretData = m_credentials.secretData + "-wrong";

        QCOMPARE(connectToServer(credentials), ErrorCode::SshRequestDeniedError);
    }

    void privateKeyReachesAuthenticationWithTrustedHostKey()
    {
        ServerCredentials credentials = credentialsWithHostKey(m_serverHostKey);
        credentials.secretData = unauthorizedPrivateKey();
        QVERIFY(!credentials.secretData.isEmpty());

        QCOMPARE(connectToServer(credentials), ErrorCode::SshRequestDeniedError);
    }

    void changedHostKeyIsRejectedBeforeAuthentication_data()
    {
        addSecretDataRows();
    }

    void changedHostKeyIsRejectedBeforeAuthentication()
    {
        QFETCH(QString, secretData);
        QVERIFY(!secretData.isEmpty());

        const QString pinnedHostKey = forgedHostKey(keyTypeOf(m_serverHostKey));
        ServerCredentials credentials = credentialsWithHostKey(pinnedHostKey);
        credentials.secretData = secretData;

        QCOMPARE(connectToServer(credentials), ErrorCode::SshHostKeyMismatchError);

        const libssh::HostKeyRejection rejection = libssh::Client::lastHostKeyRejection();
        QCOMPARE(rejection.pinnedHostKey, pinnedHostKey);
        QCOMPARE(rejection.seenHostKey, m_serverHostKey);
    }

    void checkHostKeyDoesNotAuthenticate()
    {
        ServerCredentials credentials = credentialsWithHostKey(m_serverHostKey);
        credentials.secretData = m_credentials.secretData + "-wrong";

        libssh::Client client;
        QCOMPARE(client.checkHostKey(credentials), ErrorCode::NoError);
        QCOMPARE(client.checkHostKey(credentialsWithHostKey(QString())), ErrorCode::SshHostKeyUnknownError);
        QCOMPARE(client.checkHostKey(credentialsWithHostKey(forgedHostKey(keyTypeOf(m_serverHostKey)))),
                 ErrorCode::SshHostKeyMismatchError);
    }

    void pinnedHostKeyTypeIsNegotiated()
    {
        const QString pinnedHostKey = forgedHostKey("ecdsa-sha2-nistp256");

        QCOMPARE(connectToServer(credentialsWithHostKey(pinnedHostKey)), ErrorCode::SshHostKeyMismatchError);

        const QString seenHostKey = libssh::Client::lastHostKeyRejection().seenHostKey;
        qInfo() << "Server host key with pinned ecdsa type:" << seenHostKey;
        QCOMPARE(keyTypeOf(seenHostKey), QString("ecdsa-sha2-nistp256"));
    }

    void pinnedHostKeyTypeMissingOnServerIsRejected()
    {
        const QString pinnedHostKey = forgedHostKey("sk-ssh-ed25519@openssh.com");

        QCOMPARE(connectToServer(credentialsWithHostKey(pinnedHostKey)), ErrorCode::SshHostKeyMismatchError);

        const libssh::HostKeyRejection rejection = libssh::Client::lastHostKeyRejection();
        QCOMPARE(rejection.pinnedHostKey, pinnedHostKey);
        QCOMPARE(rejection.seenHostKey, m_serverHostKey);
    }
};

QTEST_MAIN(TestSshHostKey)
#include "testSshHostKey.moc"
