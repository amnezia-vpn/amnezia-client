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
    const Key *keyAt(const QString &path);
    bool isKnownAnywhere(const QString &key);
    bool belongsToOuterLevel(const QString &path, const QString &key);
    bool matches(Type type, const QJsonValue &value);
    struct IntendedKey
    {
        QString name;
        bool isOnlyMatch = true;
    };

    IntendedKey intendedKey(const QString &key, const QJsonValue &value, const QString &path, const QJsonObject &present);

} // namespace amnezia::xrayInboundSchema

#endif // XRAYINBOUNDSCHEMA_H
