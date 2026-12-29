#include "systemThemeListener.h"

#include <QGuiApplication>
#include <QStyleHints>

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    #include <QDBusConnection>
    #include <QDBusPendingReply>

namespace
{
    const QString appearance = QStringLiteral("org.freedesktop.appearance");
    const QString colorSchemeKey = QStringLiteral("color-scheme");
}
#elif defined(Q_OS_WINDOWS)
    #include "platforms/windows/windowsThemeListener.h"
#endif

SystemThemeListener::SystemThemeListener(QObject *parent) : QObject(parent)
{
#ifdef Q_OS_WINDOWS
    auto *listener = new WindowsThemeListener(this);
    m_applicationColorScheme = listener->applicationColorScheme();
    m_windowsColorScheme = listener->colorScheme();
    m_systemColorScheme =
            m_windowsColorScheme == Qt::ColorScheme::Unknown ? m_applicationColorScheme : m_windowsColorScheme;
    connect(listener, &WindowsThemeListener::applicationColorSchemeChanged, this,
            &SystemThemeListener::updateApplicationColorScheme);
    connect(listener, &WindowsThemeListener::colorSchemeChanged, this, [this](Qt::ColorScheme colorScheme) {
        m_windowsColorScheme = colorScheme;
        updateSystemColorScheme(colorScheme == Qt::ColorScheme::Unknown ? m_applicationColorScheme : colorScheme);
    });
#else
    auto *styleHints = QGuiApplication::styleHints();
    m_applicationColorScheme = styleHints->colorScheme();
    m_systemColorScheme = m_applicationColorScheme;
    #if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    const QString service = QStringLiteral("org.freedesktop.portal.Desktop");
    const QString path = QStringLiteral("/org/freedesktop/portal/desktop");
    const QString interface = QStringLiteral("org.freedesktop.portal.Settings");
    auto bus = QDBusConnection::sessionBus();
    bus.connect(service, path, interface, "SettingChanged", this,
                SLOT(portalSettingChanged(QString, QString, QDBusVariant)));
    auto request = QDBusMessage::createMethodCall(service, path, interface, "Read");
    request << appearance << colorSchemeKey;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(request), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        QDBusPendingReply<QDBusVariant> reply = *call;
        if (reply.isValid()) {
            portalSettingChanged(appearance, colorSchemeKey, reply.value().variant().value<QDBusVariant>());
        }
    });
    connect(styleHints, &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme scheme) {
        if (m_portalColorScheme == Qt::ColorScheme::Unknown) {
            updateApplicationColorScheme(scheme);
        }
    });
    #else
    connect(styleHints, &QStyleHints::colorSchemeChanged, this, &SystemThemeListener::updateApplicationColorScheme);
    #endif
#endif
}

Qt::ColorScheme SystemThemeListener::applicationColorScheme() const
{
    return m_applicationColorScheme;
}

Qt::ColorScheme SystemThemeListener::systemColorScheme() const
{
    return m_systemColorScheme;
}

void SystemThemeListener::updateApplicationColorScheme(Qt::ColorScheme colorScheme)
{
    if (m_applicationColorScheme == colorScheme) {
        return;
    }
    m_applicationColorScheme = colorScheme;
    emit applicationColorSchemeChanged(colorScheme);
#ifdef Q_OS_WINDOWS
    if (m_windowsColorScheme != Qt::ColorScheme::Unknown) {
        return;
    }
#endif
    updateSystemColorScheme(colorScheme);
}

void SystemThemeListener::updateSystemColorScheme(Qt::ColorScheme colorScheme)
{
    if (m_systemColorScheme == colorScheme) {
        return;
    }
    m_systemColorScheme = colorScheme;
    emit systemColorSchemeChanged(colorScheme);
}

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
void SystemThemeListener::portalSettingChanged(const QString &group, const QString &key, const QDBusVariant &value)
{
    if (group != appearance || key != colorSchemeKey) {
        return;
    }
    switch (value.variant().toUInt()) {
    case 1: m_portalColorScheme = Qt::ColorScheme::Dark; break;
    case 2: m_portalColorScheme = Qt::ColorScheme::Light; break;
    default: m_portalColorScheme = Qt::ColorScheme::Unknown; break;
    }
    updateApplicationColorScheme(m_portalColorScheme == Qt::ColorScheme::Unknown
                                         ? QGuiApplication::styleHints()->colorScheme()
                                         : m_portalColorScheme);
}
#endif
