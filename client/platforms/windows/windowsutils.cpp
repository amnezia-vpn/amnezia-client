/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "windowsutils.h"

#include <Windows.h>
#include <cfgmgr32.h>
#include <errhandlingapi.h>

#include <QFileInfo>
#include <QScopeGuard>
#include <QSettings>
#include <QSysInfo>
#include <QVector>

#include "logger.h"

namespace {
Logger logger("WindowsUtils");
}  // namespace

constexpr const int WINDOWS_11_BUILD =
    22000;  // Build Number of the first release win 11 iso

constexpr const wchar_t* WINTUN_ENUMERATOR = L"SWD\\WINTUN";
constexpr const wchar_t* NETWORK_SETUP_SERVICE = L"NetSetupSvc";
constexpr const int NETWORK_SETUP_SERVICE_TIMEOUT_SEC = 15;

QString WindowsUtils::getErrorMessage(quint32 code) {
  LPSTR messageBuffer = nullptr;
  size_t size = FormatMessageA(
      FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
          FORMAT_MESSAGE_IGNORE_INSERTS,
      nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
      (LPSTR)&messageBuffer, 0, nullptr);

  std::string message(messageBuffer, size);
  QString result(message.c_str());
  LocalFree(messageBuffer);
  return result;
}

QString WindowsUtils::getErrorMessage() {
  return getErrorMessage(GetLastError());
}

// A simple function to log windows error messages.
void WindowsUtils::windowsLog(const QString& msg) {
  QString errmsg = getErrorMessage();
  logger.error() << msg << "-" << errmsg;
}

// Static
QString WindowsUtils::windowsVersion() {
  QSettings regCurrentVersion(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
      QSettings::NativeFormat);

  int buildNr = regCurrentVersion.value("CurrentBuild").toInt();
  if (buildNr >= WINDOWS_11_BUILD) {
    return "11";
  }
  return QSysInfo::productVersion();
}

// static
void WindowsUtils::forceCrash() {
  RaiseException(0x0000DEAD, EXCEPTION_NONCONTINUABLE, 0, NULL);
}

namespace {

QString serviceStateName(DWORD state) {
  switch (state) {
    case SERVICE_STOPPED:
      return "stopped";
    case SERVICE_START_PENDING:
      return "start pending";
    case SERVICE_STOP_PENDING:
      return "stop pending";
    case SERVICE_RUNNING:
      return "running";
    default:
      return QString("state %1").arg(state);
  }
}

QString serviceStartTypeName(DWORD startType) {
  switch (startType) {
    case SERVICE_AUTO_START:
      return "auto";
    case SERVICE_DEMAND_START:
      return "demand";
    case SERVICE_DISABLED:
      return "disabled";
    default:
      return QString("start type %1").arg(startType);
  }
}

void logServiceState(const QString& name) {
  SC_HANDLE scm = OpenSCManager(nullptr, nullptr, SC_MANAGER_CONNECT);
  if (scm == nullptr) {
    WindowsUtils::windowsLog("Failed to open SCManager");
    return;
  }
  auto scmGuard = qScopeGuard([&] { CloseServiceHandle(scm); });

  SC_HANDLE service = OpenService(scm, (const wchar_t*)name.utf16(),
                                  SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG);
  if (service == nullptr) {
    WindowsUtils::windowsLog("Failed to open the service " + name);
    return;
  }
  auto serviceGuard = qScopeGuard([&] { CloseServiceHandle(service); });

  SERVICE_STATUS status;
  QString state = QueryServiceStatus(service, &status)
                      ? serviceStateName(status.dwCurrentState)
                      : QString("unknown state");

  DWORD required = 0;
  QueryServiceConfig(service, nullptr, 0, &required);
  QByteArray buffer(required, 0);
  auto* config = reinterpret_cast<LPQUERY_SERVICE_CONFIG>(buffer.data());
  QString startType =
      config != nullptr && QueryServiceConfig(service, config, required, &required)
          ? serviceStartTypeName(config->dwStartType)
          : QString("unknown start type");

  logger.debug() << name << "is" << state << "with start type" << startType;
}

struct WintunDevice {
  QString id;
  QString name;
  ULONG status = 0;
  ULONG problem = 0;
  bool located = false;
  bool present = false;
};

QString devNodeName(DEVINST device) {
  wchar_t buffer[MAX_PATH] = {};
  ULONG type = 0;

  ULONG size = sizeof(buffer);
  if (CM_Get_DevNode_Registry_PropertyW(device, CM_DRP_FRIENDLYNAME, &type,
                                        buffer, &size, 0) == CR_SUCCESS) {
    return QString::fromWCharArray(buffer);
  }

  size = sizeof(buffer);
  if (CM_Get_DevNode_Registry_PropertyW(device, CM_DRP_DEVICEDESC, &type, buffer,
                                        &size, 0) == CR_SUCCESS) {
    return QString::fromWCharArray(buffer);
  }

  return {};
}

QVector<WintunDevice> wintunDevices() {
  ULONG length = 0;
  if (CM_Get_Device_ID_List_SizeW(&length, WINTUN_ENUMERATOR,
                                  CM_GETIDLIST_FILTER_ENUMERATOR) != CR_SUCCESS) {
    logger.warning() << "Failed to size the Wintun device list";
    return {};
  }

  if (length == 0) {
    return {};
  }

  QVector<wchar_t> buffer(length, 0);
  if (CM_Get_Device_ID_ListW(WINTUN_ENUMERATOR, buffer.data(), length,
                             CM_GETIDLIST_FILTER_ENUMERATOR) != CR_SUCCESS) {
    logger.warning() << "Failed to enumerate the Wintun devices";
    return {};
  }

  QVector<WintunDevice> devices;
  for (const wchar_t* id = buffer.constData(); *id != 0; id += wcslen(id) + 1) {
    WintunDevice device;
    device.id = QString::fromWCharArray(id);

    DEVINST handle = 0;
    if (CM_Locate_DevNodeW(&handle, const_cast<wchar_t*>(id),
                           CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS) {
      device.located = true;
      device.present = true;
    } else if (CM_Locate_DevNodeW(&handle, const_cast<wchar_t*>(id),
                                  CM_LOCATE_DEVNODE_PHANTOM) == CR_SUCCESS) {
      device.located = true;
    }

    if (device.located) {
      CM_Get_DevNode_Status(&device.status, &device.problem, handle, 0);
      device.name = devNodeName(handle);
    }

    devices.append(device);
  }

  return devices;
}

void logWintunDevices() {
  const QVector<WintunDevice> devices = wintunDevices();
  if (devices.isEmpty()) {
    logger.debug() << "No Wintun devices are registered";
    return;
  }

  for (const WintunDevice& device : devices) {
    if (!device.located) {
      logger.debug() << "Wintun device" << device.id << "cannot be located";
      continue;
    }

    logger.debug() << "Wintun device" << device.id << device.name
                   << (device.present ? "present" : "phantom") << "status"
                   << QString::number(device.status, 16) << "problem code"
                   << QString::number(device.problem, 16);
  }
}

}  // namespace

// static
bool WindowsUtils::ensureNetworkSetupService() {
  SC_HANDLE scm = OpenSCManager(nullptr, nullptr, SC_MANAGER_CONNECT);
  if (scm == nullptr) {
    WindowsUtils::windowsLog("Failed to open SCManager");
    return false;
  }
  auto scmGuard = qScopeGuard([&] { CloseServiceHandle(scm); });

  SC_HANDLE service =
      OpenService(scm, NETWORK_SETUP_SERVICE,
                  SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG |
                      SERVICE_CHANGE_CONFIG | SERVICE_START);
  if (service == nullptr) {
    WindowsUtils::windowsLog("Failed to open the Network Setup Service");
    return false;
  }
  auto serviceGuard = qScopeGuard([&] { CloseServiceHandle(service); });

  DWORD required = 0;
  QueryServiceConfig(service, nullptr, 0, &required);
  QByteArray buffer(required, 0);
  auto* config = reinterpret_cast<LPQUERY_SERVICE_CONFIG>(buffer.data());
  if (config == nullptr ||
      !QueryServiceConfig(service, config, required, &required)) {
    WindowsUtils::windowsLog("Failed to read the Network Setup Service config");
    return false;
  }

  if (config->dwStartType == SERVICE_DISABLED) {
    logger.warning() << "The Network Setup Service is disabled, enabling it";
    if (!ChangeServiceConfig(service, SERVICE_NO_CHANGE, SERVICE_DEMAND_START,
                             SERVICE_NO_CHANGE, nullptr, nullptr, nullptr,
                             nullptr, nullptr, nullptr, nullptr)) {
      WindowsUtils::windowsLog("Failed to enable the Network Setup Service");
      return false;
    }
  }

  SERVICE_STATUS status;
  if (QueryServiceStatus(service, &status) &&
      status.dwCurrentState == SERVICE_RUNNING) {
    return true;
  }

  if (!StartService(service, 0, nullptr) &&
      GetLastError() != ERROR_SERVICE_ALREADY_RUNNING) {
    WindowsUtils::windowsLog("Failed to start the Network Setup Service");
    return false;
  }

  for (int i = 0; i < NETWORK_SETUP_SERVICE_TIMEOUT_SEC; ++i) {
    if (QueryServiceStatus(service, &status) &&
        status.dwCurrentState == SERVICE_RUNNING) {
      logger.debug() << "The Network Setup Service is running";
      return true;
    }
    Sleep(1000);
  }

  logger.warning() << "The Network Setup Service did not start";
  return false;
}

namespace {

QString notifyObjectPath(const QString& clsid) {
  QSettings server(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\Classes\\CLSID\\" + clsid + "\\InprocServer32",
      QSettings::NativeFormat);

  QString path = server.value(".").toString();
  if (path.isEmpty()) {
    path = server.value("Default").toString();
  }
  if (path.isEmpty()) {
    return {};
  }

  wchar_t expanded[MAX_PATH] = {};
  const DWORD size = ExpandEnvironmentStringsW((const wchar_t*)path.utf16(),
                                               expanded, MAX_PATH);
  if (size == 0 || size > MAX_PATH) {
    return path;
  }
  return QString::fromWCharArray(expanded);
}

void logBrokenNetworkComponents() {
  QSettings network(
      "HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\Network",
      QSettings::NativeFormat);

  for (const QString& classGuid : network.childGroups()) {
    network.beginGroup(classGuid);
    auto groupGuard = qScopeGuard([&] { network.endGroup(); });

    for (const QString& componentGuid : network.childGroups()) {
      const QString clsid =
          network.value(componentGuid + "/Ndi/CLSID").toString();
      if (clsid.isEmpty()) {
        continue;
      }

      const QString path = notifyObjectPath(clsid);
      if (path.isEmpty() || QFileInfo::exists(path)) {
        continue;
      }

      logger.error() << "The network component"
                     << network.value(componentGuid + "/ComponentId").toString()
                     << "is registered but its notify object" << path
                     << "is missing, Windows cannot configure new adapters";
    }
  }
}

}  // namespace

// static
void WindowsUtils::logNetworkStackDiagnostics() {
  logServiceState(QString::fromWCharArray(NETWORK_SETUP_SERVICE));
  logWintunDevices();
  logBrokenNetworkComponents();
}
