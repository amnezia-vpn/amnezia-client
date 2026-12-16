#ifndef IOSQRSCANNER_H
#define IOSQRSCANNER_H

#include <functional>

#include <QString>

namespace iosQrScanner
{
    using CodeHandler = std::function<bool(const QString &code)>;
    using AccessDeniedHandler = std::function<void()>;

    void present(const QString &title, const QString &hint, CodeHandler onCode, AccessDeniedHandler onAccessDenied);
    void setProgress(const QString &text, float value);
    void dismiss();
}

#endif // IOSQRSCANNER_H
