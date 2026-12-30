#include "daemon/activesessionuser.h"

#include <CoreFoundation/CoreFoundation.h>
#include <SystemConfiguration/SystemConfiguration.h>

QList<uid_t> activeSessionUids()
{
    uid_t uid = 0;
    CFStringRef name = SCDynamicStoreCopyConsoleUser(nullptr, &uid, nullptr);
    if (name == nullptr) {
        return {};
    }

    const bool isLoginWindow = CFStringCompare(name, CFSTR("loginwindow"), 0) == kCFCompareEqualTo;
    CFRelease(name);
    if (isLoginWindow) {
        return {};
    }
    return { uid };
}
