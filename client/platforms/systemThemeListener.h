#ifndef SYSTEMTHEMELISTENER_H
#define SYSTEMTHEMELISTENER_H

#include <QObject>

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    #include <QDBusVariant>
#endif

class SystemThemeListener : public QObject
{
    Q_OBJECT

public:
    explicit SystemThemeListener(QObject *parent = nullptr);

    Qt::ColorScheme applicationColorScheme() const;
    Qt::ColorScheme systemColorScheme() const;

signals:
    void applicationColorSchemeChanged(Qt::ColorScheme colorScheme);
    void systemColorSchemeChanged(Qt::ColorScheme colorScheme);

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
private slots:
    void portalSettingChanged(const QString &group, const QString &key, const QDBusVariant &value);
#endif

private:
    void updateApplicationColorScheme(Qt::ColorScheme colorScheme);
    void updateSystemColorScheme(Qt::ColorScheme colorScheme);

    Qt::ColorScheme m_applicationColorScheme = Qt::ColorScheme::Unknown;
    Qt::ColorScheme m_systemColorScheme = Qt::ColorScheme::Unknown;
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    Qt::ColorScheme m_portalColorScheme = Qt::ColorScheme::Unknown;
#elif defined(Q_OS_WINDOWS)
    Qt::ColorScheme m_windowsColorScheme = Qt::ColorScheme::Unknown;
#endif
};

#endif
