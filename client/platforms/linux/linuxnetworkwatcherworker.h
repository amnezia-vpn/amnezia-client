/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef LINUXNETWORKWATCHERWORKER_H
#define LINUXNETWORKWATCHERWORKER_H

#include <QDBusUnixFileDescriptor>
#include <QMap>
#include <QObject>
#include <QVariant>

class QThread;

class LinuxNetworkWatcherWorker final : public QObject {
  Q_OBJECT
  Q_DISABLE_COPY_MOVE(LinuxNetworkWatcherWorker)

 public:
  explicit LinuxNetworkWatcherWorker(QThread* thread);
  ~LinuxNetworkWatcherWorker();

  void checkDevices();

 signals:
  void unsecuredNetwork(const QString& networkName, const QString& networkId);
  void wakeup();
  void networkChanged();

 public slots:
  void initialize();
  void tunnelConnected();

  private slots:
  void propertyChanged(QString interface, QVariantMap properties,
                       QStringList list);
  void NMStateChanged(quint32 state);

 private:
  // We collect the list of DBus wifi network device paths during the
  // initialization. When a property of them changes, we check if the access
  // point is active and unsecure.
  QStringList m_devicePaths;
  void rememberGlobalPath(bool connected = false);
  struct MetricCycle {
    QMap<QByteArray, QPair<int, quint32>> pending;
    QList<qint64> metrics;
    int events = 0;
    int increaseEvents = 2;
    QByteArray tentativeUla;
    bool siteSeen = false;
    bool allowLocalAddress = false;
    bool allowLocalPrefix = false;
    bool readChanges(const QDBusUnixFileDescriptor &monitor, bool newSite = false, bool expectLocal = false);
  };
  MetricCycle m_cycle;
  QList<qint64> m_defaultMetrics;
  QDBusUnixFileDescriptor m_routeMonitor;
  QStringList m_globalInterfaces;
  QStringList m_siteInterfaces;
  quint64 m_generation = 0;
  quint32 m_previousState = 0;
};

#endif  // LINUXNETWORKWATCHERWORKER_H
