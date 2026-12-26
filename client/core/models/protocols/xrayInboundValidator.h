#ifndef XRAYINBOUNDVALIDATOR_H
#define XRAYINBOUNDVALIDATOR_H

#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace amnezia
{

    struct XrayInboundFix
    {
        int offset = 0;
        int length = 0;
        QString text;
    };

    struct XrayInboundIssue
    {
        enum class Level {
            Error,
            Info,
        };

        Level level = Level::Error;
        int line = 1;
        int column = 0;
        QString message;
        std::optional<XrayInboundFix> fix;
    };

    struct XrayInboundValidation
    {
        bool parsed = false;
        QJsonObject inbound;
        QList<XrayInboundIssue> issues;

        bool isValid() const;
        const XrayInboundIssue *firstError() const;
    };

    XrayInboundValidation validateXrayInbound(const QString &text);
    bool isValidXraySite(const QString &name);
    bool isValidXrayDomain(const QString &name);

} // namespace amnezia

#endif // XRAYINBOUNDVALIDATOR_H
