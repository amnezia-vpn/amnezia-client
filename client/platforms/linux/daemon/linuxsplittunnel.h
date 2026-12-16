#ifndef LINUXSPLITTUNNEL_H
#define LINUXSPLITTUNNEL_H

#include <QHash>
#include <QObject>
#include <QSet>
#include <QSocketNotifier>
#include <QStringList>
#include <QTimer>

class LinuxSplitTunnel final : public QObject
{
    Q_OBJECT

public:
    static constexpr quint32 kExcludedSocketMark = 0x3212;

    explicit LinuxSplitTunnel(QObject *parent = nullptr);
    ~LinuxSplitTunnel();

    bool start(const QStringList &appPaths);
    void stop();

private slots:
    void procEventsReady();
    void routeEventsReady();
    void syncBypassTable();

private:
    bool createCgroup();
    bool attachSocketMarkProgram();
    void detachSocketMarkProgram();
    bool openProcEvents();
    bool openRouteEvents();
    void closeEventSockets();
    void addRoutingRules();
    void removeRoutingRules();

    void excludeRunningProcesses();
    void excludeIfMatches(qint64 pid);
    bool isExcludedApp(qint64 pid) const;
    void moveToExcludedCgroup(qint64 pid);
    void restoreExcludedProcesses();
    QString originalCgroup(qint64 pid) const;

    QString m_cgroupRoot;
    QString m_cgroupPath;
    QSet<QString> m_appPaths;
    QSet<QString> m_scriptPaths;
    QHash<qint64, QString> m_originalCgroups;

    int m_programFd = -1;
    int m_procSocket = -1;
    int m_routeSocket = -1;
    QSocketNotifier *m_procNotifier = nullptr;
    QSocketNotifier *m_routeNotifier = nullptr;
    QTimer m_syncTimer;
};

#endif // LINUXSPLITTUNNEL_H
