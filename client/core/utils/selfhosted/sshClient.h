#ifndef SSHCLIENT_H
#define SSHCLIENT_H

#include <QObject>
#include <QFile>
#include <QMutex>

#include <fcntl.h>

#include <libssh/libssh.h>

#include "core/utils/errorCodes.h"
#include "core/utils/routeModes.h"
#include "core/utils/commonStructs.h"

using namespace amnezia;

namespace libssh {
    enum ScpOverwriteMode {
        /*! Overwrite any existing files */
        ScpOverwriteExisting = O_TRUNC,
        /*! Append new content if the file already exists */
        ScpAppendToExisting = O_APPEND
    };

    struct HostKeyRejection
    {
        QString hostName;
        int port = 0;
        QString pinnedHostKey;
        QString seenHostKey;
    };

    class Client : public QObject
    {
        Q_OBJECT
    public:
        Client() = default;
        ~Client() = default;

        ErrorCode connectToHost(const ServerCredentials &credentials);
        ErrorCode checkHostKey(const ServerCredentials &credentials);
        void disconnectFromHost();
        ErrorCode executeCommand(const QString &data,
                                 const std::function<ErrorCode (const QString &, Client &)> &cbReadStdOut,
                                 const std::function<ErrorCode (const QString &, Client &)> &cbReadStdErr);
        ErrorCode writeResponse(const QString &data);
        ErrorCode scpFileCopy(const ScpOverwriteMode overwriteMode,
                               const QString &localPath,
                               const QString &remotePath,
                               const QString &fileDesc);
        ErrorCode getDecryptedPrivateKey(const ServerCredentials &credentials, QString &decryptedPrivateKey, const std::function<QString()> &passphraseCallback);

        static HostKeyRejection lastHostKeyRejection();

    private:
        ErrorCode connectAndVerifyHostKey(const ServerCredentials &credentials);
        ErrorCode connectSession(const ServerCredentials &credentials, const QString &hostKeyAlgorithms);
        QString serverHostKey();
        static QString hostKeyAlgorithms(const QString &hostKey);
        static ErrorCode rejectHostKey(const ServerCredentials &credentials, const QString &seenHostKey);
        ErrorCode closeChannel();
        void closeScpSession();
        ErrorCode fromLibsshErrorCode();
        ErrorCode fromFileErrorCode(QFileDevice::FileError fileError);
        static int callback(const char *prompt, char *buf, size_t len, int echo, int verify, void *userdata);

        ssh_session m_session = nullptr;
        ssh_channel m_channel = nullptr;
        ssh_scp m_scpSession = nullptr;

        static std::function<QString()> m_passphraseCallback;

        static QMutex m_hostKeyRejectionMutex;
        static HostKeyRejection m_lastHostKeyRejection;
    signals:
        void writeToChannelFinished();
        void scpFileCopyFinished();
    };
}

#endif // SSHCLIENT_H
