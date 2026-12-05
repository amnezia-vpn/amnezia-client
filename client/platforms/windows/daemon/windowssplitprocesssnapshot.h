/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef WINDOWSSPLITPROCESSSNAPSHOT_H
#define WINDOWSSPLITPROCESSSNAPSHOT_H

#include <QHash>
#include <QMap>
#include <windows.h>

#include <string>

namespace WindowsSplitProcessSnapshot {

struct ProcessInfo {
  DWORD ProcessId;
  DWORD ParentProcessId;
  FILETIME CreationTime;
  std::wstring DevicePath;
};

// The driver follows these links when it applies app exclusions. Toolhelp
// reports the creator's original PID even after Windows assigns it to a new
// process. Keep a link only when both processes belong to this snapshot.
inline qsizetype validateParents(QMap<DWORD, ProcessInfo>& processes) {
  const FILETIME unknownTime{};
  QHash<DWORD, DWORD> visitedFrom;
  qsizetype removed = 0;
  for (auto start = processes.begin(); start != processes.end(); ++start) {
    auto child = start;
    while (child->ParentProcessId && !visitedFrom.contains(child.key())) {
      visitedFrom.insert(child.key(), start.key());
      auto parent = processes.find(child->ParentProcessId);
      // Creation times can tie. Keep valid ties, but cut the link if it
      // revisits a process in this walk. Each edge is checked only once.
      auto seen = visitedFrom.constFind(child->ParentProcessId);
      if (parent == processes.end() ||
          CompareFileTime(&parent->CreationTime, &unknownTime) == 0 ||
          CompareFileTime(&child->CreationTime, &unknownTime) == 0 ||
          CompareFileTime(&parent->CreationTime, &child->CreationTime) > 0 ||
          (seen != visitedFrom.cend() && seen.value() == start.key())) {
        child->ParentProcessId = 0;
        ++removed;
        break;
      }
      child = parent;
    }
  }
  return removed;
}

}  // namespace WindowsSplitProcessSnapshot

#endif  // WINDOWSSPLITPROCESSSNAPSHOT_H
