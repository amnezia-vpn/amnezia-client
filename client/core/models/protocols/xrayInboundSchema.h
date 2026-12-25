#ifndef XRAYINBOUNDSCHEMA_H
#define XRAYINBOUNDSCHEMA_H

#include <QJsonObject>
#include <QMap>
#include <QString>

namespace amnezia::xrayInboundSchema
{

    enum class Type {
        Any,
        String,
        Bool,
        Integer,
        Unsigned,
        Object,
        Array,
        StringList,
        Unsupported,
    };

    struct Key
    {
        Type type = Type::Any;
        QString replacement;
    };

    using Keys = QMap<QString, Key>;

    const Keys *keysAt(const QString &path);
    bool matches(Type type, const QJsonValue &value);
    QString similarKey(const QString &key, const Keys &known, const QJsonObject &present);

} // namespace amnezia::xrayInboundSchema

#endif // XRAYINBOUNDSCHEMA_H
