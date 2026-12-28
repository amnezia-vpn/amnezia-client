#include "xraySettingsModel.h"

#include "logger.h"

#include "core/models/protocols/xrayInbound.h"
#include "core/models/protocols/xrayInboundValidator.h"
#include "ui/models/protocols/xrayPresetsModel.h"

using namespace amnezia;

namespace
{
    Logger logger("XraySettingsModel");

    bool isValidPort(const QString &port)
    {
        const int number = port.toInt();
        return number >= 1 && number <= 65535;
    }

    QString issueText(const XrayInboundIssue &issue)
    {
        return QObject::tr("Line %1: %2").arg(issue.line).arg(issue.message);
    }

    QString fixLabel(const XrayInboundFix &fix, const QString &text)
    {
        if (fix.length > 0 && !fix.text.isEmpty()) {
            return QObject::tr("Replace");
        }
        if (fix.length == 0) {
            return QObject::tr("Add comma");
        }
        return text.at(fix.offset) == QLatin1Char(',') ? QObject::tr("Remove comma") : QObject::tr("Remove character");
    }

    QVariantMap draftError(const XrayInboundIssue &issue, const QString &text)
    {
        QVariantMap error { { QStringLiteral("line"), issue.line }, { QStringLiteral("message"), issueText(issue) } };
        if (issue.fix) {
            error.insert(QStringLiteral("fixLabel"), fixLabel(*issue.fix, text));
            error.insert(QStringLiteral("fixOffset"), issue.fix->offset);
            error.insert(QStringLiteral("fixLength"), issue.fix->length);
            error.insert(QStringLiteral("fixText"), issue.fix->text);
        }
        return error;
    }
}

XraySettingsModel::XraySettingsModel(XrayPresetsModel *presetsModel, QObject *parent)
    : QObject(parent), m_presetsModel(presetsModel)
{
    connect(m_presetsModel, &XrayPresetsModel::presetsChanged, this, &XraySettingsModel::forgetRemovedPreset);
    connect(m_presetsModel, &XrayPresetsModel::presetRenamed, this, &XraySettingsModel::changed);
}

QString XraySettingsModel::presetId() const
{
    return m_protocolConfig.serverConfig.presetId;
}

QString XraySettingsModel::presetName() const
{
    const QString name = m_presetsModel->presetName(presetId());
    return name.isEmpty() ? tr("Custom config") : name;
}

QString XraySettingsModel::presetSummary() const
{
    if (presetEdited()) {
        return presetName() + QStringLiteral(" · ") + tr("edited");
    }
    const auto preset = m_presetsModel->preset(presetId());
    return preset && !preset->summary.isEmpty() ? preset->name + QStringLiteral(" · ") + preset->summary : presetName();
}

bool XraySettingsModel::presetEdited() const
{
    const auto preset = m_presetsModel->preset(presetId());
    if (!preset) {
        return false;
    }
    const QString expected = xrayInbound::withServer(preset->inbound, serverName(), port());
    return xrayInbound::normalized(expected) != xrayInbound::normalized(inboundText());
}

bool XraySettingsModel::hasJsonEdits() const
{
    if (m_presetsModel->preset(presetId())) {
        return presetEdited();
    }
    return xrayInbound::normalized(inboundText())
            != xrayInbound::normalized(m_originalProtocolConfig.serverConfig.inboundTemplate);
}

bool XraySettingsModel::usesOwnDomain() const
{
    return xrayEffective::security(m_protocolConfig.serverConfig) == QLatin1String(protocols::xray::securityTls);
}

QString XraySettingsModel::serverName() const
{
    const XrayServerConfig &srv = m_protocolConfig.serverConfig;
    return usesOwnDomain() ? srv.domain : srv.site;
}

bool XraySettingsModel::serverNameValid() const
{
    return usesOwnDomain() ? isValidXrayDomain(serverName()) : isValidXraySite(serverName());
}

void XraySettingsModel::setServerName(const QString &name)
{
    if (name.trimmed() != serverName()) {
        applyServer(name.trimmed(), port());
    }
}

QString XraySettingsModel::port() const
{
    return m_protocolConfig.serverConfig.port;
}

bool XraySettingsModel::portValid() const
{
    return isValidPort(port());
}

void XraySettingsModel::setPort(const QString &port)
{
    const QString updated = isValidPort(port) ? QString::number(port.toInt()) : port;
    if (updated != this->port()) {
        applyServer(serverName(), updated);
    }
}

QString XraySettingsModel::fingerprint() const
{
    return xrayEffective::clientFingerprint(m_protocolConfig.serverConfig);
}

void XraySettingsModel::setFingerprint(const QString &fingerprint)
{
    if (fingerprint == this->fingerprint()) {
        return;
    }
    m_protocolConfig.serverConfig.fingerprint = fingerprint;
    logger.info() << "setFingerprint:" << fingerprint;
    emit changed();
}

QString XraySettingsModel::inboundText() const
{
    return m_protocolConfig.serverConfig.inboundTemplate;
}

bool XraySettingsModel::hasUnsavedChanges() const
{
    const XrayServerConfig &current = m_protocolConfig.serverConfig;
    const XrayServerConfig &original = m_originalProtocolConfig.serverConfig;
    return current.presetId != original.presetId || current.fingerprint != original.fingerprint
            || xrayInbound::normalized(current.inboundTemplate) != xrayInbound::normalized(original.inboundTemplate);
}

QString XraySettingsModel::draftText() const
{
    return m_draft;
}

bool XraySettingsModel::draftModified() const
{
    return m_draft != inboundText();
}

bool XraySettingsModel::draftValid() const
{
    return m_draftValid;
}

QList<int> XraySettingsModel::draftErrorLines() const
{
    return m_draftErrorLines;
}

QString XraySettingsModel::draftStatus() const
{
    return m_draftStatus;
}

QVariantList XraySettingsModel::draftErrors() const
{
    return m_draftErrors;
}

void XraySettingsModel::selectPreset(const QString &id)
{
    const auto preset = m_presetsModel->preset(id);
    if (!preset) {
        logger.warning() << "selectPreset: unknown preset" << id;
        return;
    }
    logger.info() << "selectPreset:" << presetId() << "->" << id << preset->name;
    m_protocolConfig.serverConfig.presetId = id;
    applyInbound(preset->inbound);
}

void XraySettingsModel::selectPresetWithDomain(const QString &id, const QString &domain)
{
    m_presetsModel->setDomain(domain);
    selectPreset(id);
}

bool XraySettingsModel::needsDomain(const QString &presetId) const
{
    return m_presetsModel->needsDomain(presetId);
}

void XraySettingsModel::resetToPreset()
{
    const XrayServerConfig &original = m_originalProtocolConfig.serverConfig;
    m_presetsModel->setServer(original.site, original.domain, original.port);
    m_protocolConfig.serverConfig.fingerprint = QString::fromLatin1(protocols::xray::defaultFingerprint);
    const bool keepsPreset = m_presetsModel->preset(presetId()) && !m_presetsModel->needsDomain(presetId());
    selectPreset(keepsPreset ? presetId() : QString::fromLatin1(xrayPresets::defaultPresetId));
}

void XraySettingsModel::openEditor()
{
    logger.info() << "openEditor: preset" << presetId() << "length" << QString::number(inboundText().size());
    m_draft = inboundText();
    refreshDraftValidation();
}

void XraySettingsModel::setDraft(const QString &text)
{
    if (text == m_draft) {
        return;
    }
    m_draft = text;
    refreshDraftValidation();
}

bool XraySettingsModel::formatDraft()
{
    const XrayInboundValidation validation = validateXrayInbound(m_draft);
    if (!validation.parsed) {
        logger.info() << "formatDraft: cannot format, JSON does not parse";
        return false;
    }
    m_draft = xrayInbound::format(validation.inbound);
    logger.info() << "formatDraft: formatted, length" << QString::number(m_draft.size());
    refreshDraftValidation();
    return true;
}

bool XraySettingsModel::commitDraft()
{
    if (!m_draftValid) {
        logger.warning() << "commitDraft: draft is invalid," << m_draftStatus;
        return false;
    }
    logger.info() << "commitDraft: modified" << (draftModified() ? "yes" : "no");
    if (draftModified()) {
        applyInbound(m_draft);
        updatePresetsServer();
    }
    return true;
}

QString XraySettingsModel::saveAsPreset(const QString &name)
{
    const QString id = m_presetsModel->addPreset(name, inboundText());
    logger.info() << "saveAsPreset:" << name << "->" << id;
    selectPreset(id);
    return id;
}

QVariantMap XraySettingsModel::validate(const QString &text) const
{
    const XrayInboundValidation validation = validateXrayInbound(text);
    const XrayInboundIssue *error = validation.firstError();
    QVariantMap result;
    result.insert(QStringLiteral("valid"), validation.isValid());
    result.insert(QStringLiteral("line"), error ? error->line : 0);
    if (error) {
        result.insert(QStringLiteral("message"), validation.parsed ? error->message : issueText(*error));
    }
    return result;
}

QStringList XraySettingsModel::validationErrors() const
{
    QStringList errors;
    for (const XrayInboundIssue &issue : validateXrayInbound(inboundText()).issues) {
        if (issue.level == XrayInboundIssue::Level::Error) {
            errors << issueText(issue);
        }
    }
    logger.info() << "validationErrors:" << QString::number(errors.size()) << errors.join(QStringLiteral(" | "));
    return errors;
}

bool XraySettingsModel::touchesServer() const
{
    const bool touches = !m_protocolConfig.serverConfig.hasEqualServerSettings(m_originalProtocolConfig.serverConfig);
    logger.info() << "touchesServer:" << (touches ? "yes" : "no");
    return touches;
}

void XraySettingsModel::updateModel(DockerContainer container, const XrayProtocolConfig &protocolConfig)
{
    m_container = container;
    m_protocolConfig = protocolConfig;
    XrayServerConfig &srv = m_protocolConfig.serverConfig;

    if (srv.inboundTemplate.isEmpty() && !srv.isThirdPartyConfig) {
        srv.inboundTemplate = xrayInbound::templateFromServerConfig(srv);
        logger.info() << "updateModel: built template from typed settings";
    }
    if (usesOwnDomain() && srv.domain.isEmpty()) {
        srv.domain = xrayInbound::templateServerName(xrayInbound::parse(srv.inboundTemplate));
    }
    m_presetsModel->setServer(srv.site, srv.domain, srv.port);
    if (srv.presetId.isEmpty()) {
        srv.presetId = xrayPresets::matchBuiltin(srv.inboundTemplate, srv.site, srv.domain, srv.port);
        logger.info() << "updateModel: preset id matched as"
                      << (srv.presetId.isEmpty() ? QStringLiteral("custom") : srv.presetId);
    }
    m_presetsModel->setSelectedId(srv.presetId);

    m_originalProtocolConfig = m_protocolConfig;
    m_draft = srv.inboundTemplate;
    refreshDraftValidation();

    logger.info() << "updateModel: container" << QString::number(static_cast<int>(container)) << "preset"
                  << srv.presetId << "port" << srv.port << "transport" << srv.transport << "security" << srv.security
                  << "flow" << srv.flow << "site" << srv.site << "thirdParty" << (srv.isThirdPartyConfig ? "yes" : "no");
    emit changed();
}

XrayProtocolConfig XraySettingsModel::getProtocolConfig()
{
    if (!m_protocolConfig.serverConfig.hasEqualServerSettings(m_originalProtocolConfig.serverConfig)) {
        m_protocolConfig.clearClientConfig();
        logger.info() << "getProtocolConfig: server settings changed, client config cleared";
    } else {
        logger.info() << "getProtocolConfig: server settings unchanged";
    }
    return m_protocolConfig;
}

void XraySettingsModel::applyInbound(const QString &text)
{
    XrayServerConfig updated = m_protocolConfig.serverConfig;
    if (!xrayInbound::applyTemplate(text, updated)) {
        logger.warning() << "applyInbound: template rejected, keeping previous settings";
        return;
    }
    applyServerConfig(updated);
}

void XraySettingsModel::applyServer(const QString &serverName, const QString &port)
{
    XrayServerConfig updated = m_protocolConfig.serverConfig;
    if (!xrayInbound::applyTemplate(xrayInbound::withServer(inboundText(), serverName, port), updated)) {
        return;
    }
    updated.port = port;
    (usesOwnDomain() ? updated.domain : updated.site) = serverName;
    applyServerConfig(updated);
    updatePresetsServer();
}

void XraySettingsModel::updatePresetsServer()
{
    const XrayServerConfig &srv = m_protocolConfig.serverConfig;
    if (serverNameValid() && portValid()) {
        m_presetsModel->setServer(srv.site, srv.domain, srv.port);
    }
}

void XraySettingsModel::applyServerConfig(const XrayServerConfig &updated)
{
    m_protocolConfig.serverConfig = updated;
    m_presetsModel->setSelectedId(updated.presetId);
    m_draft = updated.inboundTemplate;
    refreshDraftValidation();
    logger.info() << "applyServerConfig: preset" << updated.presetId << "edited" << (presetEdited() ? "yes" : "no")
                  << "unsaved" << (hasUnsavedChanges() ? "yes" : "no") << "port" << updated.port;
    emit changed();
}

void XraySettingsModel::forgetRemovedPreset()
{
    XrayServerConfig &srv = m_protocolConfig.serverConfig;
    if (srv.presetId.isEmpty() || m_presetsModel->preset(srv.presetId)) {
        return;
    }
    const QString removedId = srv.presetId;
    srv.presetId = xrayPresets::matchBuiltin(srv.inboundTemplate, srv.site, srv.domain, srv.port);
    if (m_originalProtocolConfig.serverConfig.presetId == removedId) {
        m_originalProtocolConfig.serverConfig.presetId = srv.presetId;
    }
    m_presetsModel->setSelectedId(srv.presetId);
    logger.info() << "forgetRemovedPreset:" << removedId << "->"
                  << (srv.presetId.isEmpty() ? QStringLiteral("custom") : srv.presetId) << "unsaved"
                  << (hasUnsavedChanges() ? "yes" : "no");
    emit changed();
}

void XraySettingsModel::refreshDraftValidation()
{
    const XrayInboundValidation validation = validateXrayInbound(m_draft);
    const XrayInboundIssue *error = validation.firstError();
    m_draftValid = validation.isValid();
    m_draftErrorLines.clear();
    m_draftErrors.clear();
    for (const XrayInboundIssue &issue : validation.issues) {
        if (issue.level == XrayInboundIssue::Level::Error) {
            m_draftErrorLines.append(issue.line);
            m_draftErrors.append(draftError(issue, m_draft));
        }
    }
    if (error) {
        m_draftStatus = issueText(*error);
    } else {
        m_draftStatus = tr("JSON is valid. XRay core rules are met");
    }
    logger.info() << "draft: valid" << (m_draftValid ? "yes" : "no") << "errors"
                  << QString::number(m_draftErrorLines.size()) << "modified" << (draftModified() ? "yes" : "no")
                  << "length" << QString::number(m_draft.size()) << m_draftStatus;
    emit draftChanged();
}
