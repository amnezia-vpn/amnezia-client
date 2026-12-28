#include "xrayPresetsModel.h"

#include <algorithm>

#include <QLocale>

#include "logger.h"

#include "core/repositories/secureAppSettingsRepository.h"

using namespace amnezia;

namespace
{
    Logger logger("XrayPresetsModel");
}

XrayPresetsModel::XrayPresetsModel(SecureAppSettingsRepository *appSettings, QObject *parent)
    : QAbstractListModel(parent), m_appSettings(appSettings)
{
    const QByteArray stored = m_appSettings->xrayPresets();
    if (stored.isEmpty()) {
        const QByteArray legacy = m_appSettings->takeXrayLegacySnapshots();
        if (!legacy.isEmpty()) {
            m_custom = xrayPresets::customFromLegacySnapshots(legacy);
            logger.info() << "migrated legacy XRay snapshots into custom presets:" << QString::number(m_custom.size());
            saveCustom();
        }
    } else {
        m_custom = xrayPresets::customFromStorage(stored);
        if (xrayPresets::ensureUniqueIds(m_custom)) {
            saveCustom();
        }
    }
    logger.info() << "created, custom presets" << QString::number(m_custom.size());
    rebuild();
}

int XrayPresetsModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    return m_presets.size();
}

QVariant XrayPresetsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_presets.size()) {
        return {};
    }
    const XrayPreset &item = m_presets.at(index.row());
    switch (role) {
    case IdRole: return item.id;
    case NameRole: return item.name;
    case DescriptionRole: return item.description;
    case CreatedAtRole:
        return item.createdAt.isValid() ? QLocale().toString(item.createdAt, QStringLiteral("d MMM yyyy, HH:mm"))
                                        : QString();
    case BuiltinRole: return item.builtin;
    case RecommendedRole: return item.recommended;
    case SelectedRole: return item.id == m_selectedId;
    default: return {};
    }
}

QHash<int, QByteArray> XrayPresetsModel::roleNames() const
{
    return {
        { IdRole, "presetId" },         { NameRole, "name" },       { DescriptionRole, "description" },
        { CreatedAtRole, "createdAt" }, { BuiltinRole, "builtin" }, { RecommendedRole, "recommended" },
        { SelectedRole, "selected" },
    };
}

int XrayPresetsModel::customCount() const
{
    return m_custom.size();
}

std::optional<XrayPreset> XrayPresetsModel::preset(const QString &id) const
{
    for (const XrayPreset &item : m_presets) {
        if (item.id == id) {
            return item;
        }
    }
    return std::nullopt;
}

void XrayPresetsModel::setServer(const QString &site, const QString &domain, const QString &port)
{
    if (m_site == site && m_domain == domain && m_port == port) {
        return;
    }
    logger.info() << "setServer: site" << site << "domain" << domain << "port" << port;
    m_site = site;
    m_domain = domain;
    m_port = port;
    rebuild();
}

void XrayPresetsModel::setDomain(const QString &domain)
{
    setServer(m_site, domain, m_port);
}

bool XrayPresetsModel::needsDomain(const QString &id) const
{
    const auto selected = preset(id);
    return selected && selected->usesOwnDomain && m_domain.isEmpty();
}

void XrayPresetsModel::setSelectedId(const QString &id)
{
    if (m_selectedId == id) {
        return;
    }
    logger.info() << "setSelectedId:" << m_selectedId << "->" << id;
    m_selectedId = id;
    if (!m_presets.isEmpty()) {
        emit dataChanged(index(0), index(m_presets.size() - 1), { SelectedRole });
    }
}

QString XrayPresetsModel::presetName(const QString &id) const
{
    const auto item = preset(id);
    return item ? item->name : QString();
}

QString XrayPresetsModel::presetJson(const QString &id) const
{
    const auto item = preset(id);
    logger.info() << "presetJson:" << id << (item ? "found" : "missing");
    return item ? item->inbound : QString();
}

bool XrayPresetsModel::isNameTaken(const QString &name, const QString &exceptId) const
{
    const QString trimmed = name.trimmed();
    return std::any_of(m_presets.cbegin(), m_presets.cend(), [&trimmed, &exceptId](const XrayPreset &item) {
        return item.id != exceptId && item.name.compare(trimmed, Qt::CaseInsensitive) == 0;
    });
}

QString XrayPresetsModel::availableName(const QString &name, int maxLength) const
{
    const QString trimmed = name.trimmed();
    QString candidate = trimmed.left(maxLength);
    for (int number = 2; isNameTaken(candidate); ++number) {
        const QString suffix = QStringLiteral(" (%1)").arg(number);
        candidate = trimmed.left(maxLength - suffix.size()) + suffix;
    }
    return candidate;
}

QString XrayPresetsModel::addPreset(const QString &name, const QString &inbound)
{
    const XrayPreset item = xrayPresets::makeCustom(name, inbound);
    m_custom.append(item);
    saveCustom();
    rebuild();
    logger.info() << "addPreset:" << item.id << item.name << "custom now" << QString::number(m_custom.size());
    return item.id;
}

void XrayPresetsModel::renamePreset(const QString &id, const QString &name)
{
    const auto hasId = [&id](const XrayPreset &item) { return item.id == id; };
    const auto custom = std::find_if(m_custom.begin(), m_custom.end(), hasId);
    if (custom == m_custom.end()) {
        return;
    }
    custom->name = name.trimmed();
    saveCustom();

    const auto listed = std::find_if(m_presets.begin(), m_presets.end(), hasId);
    listed->name = custom->name;
    const QModelIndex changed = index(std::distance(m_presets.begin(), listed));
    emit dataChanged(changed, changed, { NameRole });
    emit presetRenamed();
}

void XrayPresetsModel::removePreset(const QString &id)
{
    const auto before = m_custom.size();
    m_custom.erase(
            std::remove_if(m_custom.begin(), m_custom.end(), [&id](const XrayPreset &item) { return item.id == id; }),
            m_custom.end());
    logger.info() << "removePreset:" << id << "removed" << QString::number(before - m_custom.size());
    saveCustom();
    rebuild();
}

void XrayPresetsModel::rebuild()
{
    beginResetModel();
    m_presets = m_site.isEmpty() ? QList<XrayPreset>() : xrayPresets::builtins(m_site, m_domain, m_port);
    m_presets.append(m_custom);
    endResetModel();
    logger.info() << "rebuild: total" << QString::number(m_presets.size()) << "custom"
                  << QString::number(m_custom.size()) << "selected" << m_selectedId;
    emit presetsChanged();
}

void XrayPresetsModel::saveCustom()
{
    m_appSettings->setXrayPresets(xrayPresets::customToStorage(m_custom));
}
