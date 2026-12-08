/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "windowsutils.h"

#include <Windows.h>
#include <errhandlingapi.h>

#include <QScopeGuard>
#include <QSettings>
#include <QSysInfo>

#include "logger.h"

namespace {
Logger logger("WindowsUtils");
}  // namespace

constexpr const int WINDOWS_11_BUILD =
    22000;  // Build Number of the first release win 11 iso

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

// static
bool WindowsUtils::ensureNetworkSetupService() {
  SC_HANDLE scm = OpenSCManager(nullptr, nullptr, SC_MANAGER_CONNECT);
  if (scm == nullptr) {
    windowsLog("Failed to open SCManager");
    return false;
  }
  auto scmGuard = qScopeGuard([&] { CloseServiceHandle(scm); });

  SC_HANDLE service =
      OpenService(scm, NETWORK_SETUP_SERVICE,
                  SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG |
                      SERVICE_CHANGE_CONFIG | SERVICE_START);
  if (service == nullptr) {
    windowsLog("Failed to open the Network Setup Service");
    return false;
  }
  auto serviceGuard = qScopeGuard([&] { CloseServiceHandle(service); });

  DWORD required = 0;
  QueryServiceConfig(service, nullptr, 0, &required);
  QByteArray buffer(required, 0);
  auto* config = reinterpret_cast<LPQUERY_SERVICE_CONFIG>(buffer.data());
  if (config == nullptr ||
      !QueryServiceConfig(service, config, required, &required)) {
    windowsLog("Failed to read the Network Setup Service config");
    return false;
  }

  if (config->dwStartType == SERVICE_DISABLED) {
    logger.warning() << "The Network Setup Service is disabled, enabling it";
    if (!ChangeServiceConfig(service, SERVICE_NO_CHANGE, SERVICE_DEMAND_START,
                             SERVICE_NO_CHANGE, nullptr, nullptr, nullptr,
                             nullptr, nullptr, nullptr, nullptr)) {
      windowsLog("Failed to enable the Network Setup Service");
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
    windowsLog("Failed to start the Network Setup Service");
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
