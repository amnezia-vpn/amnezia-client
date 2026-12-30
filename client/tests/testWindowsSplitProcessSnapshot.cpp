#include <QTest>

#include "platforms/windows/daemon/windowssplitprocesssnapshot.h"

using namespace WindowsSplitProcessSnapshot;

namespace {
ProcessInfo process(DWORD pid, DWORD parent, DWORD creationTime) {
  return {pid, parent, {creationTime, 0}, L"example.exe"};
}
}

class TestWindowsSplitProcessSnapshot : public QObject {
  Q_OBJECT

 private slots:
  void preservesValidFamiliesIncludingEqualTimes() {
    QMap<DWORD, ProcessInfo> processes{
        {4, process(4, 12, 3)}, {8, process(8, 0, 1)},
        {12, process(12, 8, 1)}, {16, process(16, 12, 1)}};
    QCOMPARE(validateParents(processes), 0);
    QCOMPARE(processes[4].ParentProcessId, 12U);
    QCOMPARE(processes[12].ParentProcessId, 8U);
    QCOMPARE(processes[16].ParentProcessId, 12U);
  }

  void discardsReusedAndMissingParentIds() {
    QMap<DWORD, ProcessInfo> processes{
        {4, process(4, 8, 1)}, {8, process(8, 4, 2)},
        {12, process(12, 8, 3)}, {16, process(16, 20, 1)}};
    QCOMPARE(validateParents(processes), 2);
    QCOMPARE(processes[4].ParentProcessId, 0U);
    QCOMPARE(processes[8].ParentProcessId, 4U);
    QCOMPARE(processes[12].ParentProcessId, 8U);
    QCOMPARE(processes[16].ParentProcessId, 0U);
    QCOMPARE(validateParents(processes), 0);
  }

  void retainsProcessesWhoseCreationTimeIsUnavailable() {
    QMap<DWORD, ProcessInfo> processes{
        {4, process(4, 0, 1)}, {8, process(8, 4, 0)}, {12, process(12, 8, 2)}};
    QCOMPARE(validateParents(processes), 2);
    QCOMPARE(processes.size(), 3);
    QCOMPARE(processes[8].ParentProcessId, 0U);
    QCOMPARE(processes[12].ParentProcessId, 0U);
    QVERIFY(processes[8].DevicePath == L"example.exe");
  }

  void tiedTimestampsStillProduceAForest() {
    QMap<DWORD, ProcessInfo> processes{
        {4, process(4, 4, 1)}, {8, process(8, 12, 2)}, {12, process(12, 16, 2)},
        {16, process(16, 8, 2)}, {20, process(20, 12, 3)}};
    QCOMPARE(validateParents(processes), 2);
    QCOMPARE(processes[4].ParentProcessId, 0U);
    QCOMPARE(processes[20].ParentProcessId, 12U);
    for (auto pid : processes.keys()) {
      for (qsizetype depth = 0; pid != 0; ++depth) {
        QVERIFY(depth < processes.size());
        pid = processes.value(pid).ParentProcessId;
      }
    }
  }
};

QTEST_APPLESS_MAIN(TestWindowsSplitProcessSnapshot)
#include "testWindowsSplitProcessSnapshot.moc"
