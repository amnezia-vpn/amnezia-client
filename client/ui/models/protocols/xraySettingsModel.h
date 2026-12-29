#ifndef XRAYSETTINGSMODEL_H
#define XRAYSETTINGSMODEL_H

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "core/models/protocols/xrayProtocolConfig.h"
#include "core/utils/containerEnum.h"

class XrayPresetsModel;

class XraySettingsModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString presetId READ presetId NOTIFY changed)
    Q_PROPERTY(QString presetName READ presetName NOTIFY changed)
    Q_PROPERTY(QString presetSummary READ presetSummary NOTIFY changed)
    Q_PROPERTY(bool presetEdited READ presetEdited NOTIFY changed)
    Q_PROPERTY(bool hasJsonEdits READ hasJsonEdits NOTIFY changed)
    Q_PROPERTY(bool usesOwnDomain READ usesOwnDomain NOTIFY changed)
    Q_PROPERTY(QString serverName READ serverName WRITE setServerName NOTIFY changed)
    Q_PROPERTY(bool serverNameValid READ serverNameValid NOTIFY changed)
    Q_PROPERTY(QString port READ port WRITE setPort NOTIFY changed)
    Q_PROPERTY(bool portValid READ portValid NOTIFY changed)
    Q_PROPERTY(QString fingerprint READ fingerprint WRITE setFingerprint NOTIFY changed)
    Q_PROPERTY(QString inboundText READ inboundText NOTIFY changed)
    Q_PROPERTY(bool hasUnsavedChanges READ hasUnsavedChanges NOTIFY changed)

    Q_PROPERTY(QString draftText READ draftText NOTIFY draftChanged)
    Q_PROPERTY(bool draftModified READ draftModified NOTIFY draftChanged)
    Q_PROPERTY(bool draftValid READ draftValid NOTIFY draftChanged)
    Q_PROPERTY(QList<int> draftErrorLines READ draftErrorLines NOTIFY draftChanged)
    Q_PROPERTY(QString draftStatus READ draftStatus NOTIFY draftChanged)
    Q_PROPERTY(QVariantList draftErrors READ draftErrors NOTIFY draftChanged)

public:
    explicit XraySettingsModel(XrayPresetsModel *presetsModel, QObject *parent = nullptr);

    QString presetId() const;
    QString presetName() const;
    QString presetSummary() const;
    bool presetEdited() const;
    bool hasJsonEdits() const;
    bool usesOwnDomain() const;
    QString serverName() const;
    bool serverNameValid() const;
    QString port() const;
    bool portValid() const;
    QString fingerprint() const;
    QString inboundText() const;
    bool hasUnsavedChanges() const;

    QString draftText() const;
    bool draftModified() const;
    bool draftValid() const;
    QList<int> draftErrorLines() const;
    QString draftStatus() const;
    QVariantList draftErrors() const;

    void setServerName(const QString &name);
    void setPort(const QString &port);
    void setFingerprint(const QString &fingerprint);

    Q_INVOKABLE void selectPreset(const QString &id);
    Q_INVOKABLE void selectPresetWithDomain(const QString &id, const QString &domain);
    Q_INVOKABLE bool needsDomain(const QString &presetId) const;
    Q_INVOKABLE void resetToPreset();
    Q_INVOKABLE void openEditor();
    Q_INVOKABLE void setDraft(const QString &text);
    Q_INVOKABLE bool formatDraft();
    Q_INVOKABLE bool commitDraft();
    Q_INVOKABLE QString saveAsPreset(const QString &name);
    Q_INVOKABLE QVariantMap validate(const QString &text) const;
    Q_INVOKABLE QStringList validationErrors() const;
    Q_INVOKABLE bool touchesServer() const;

public slots:
    void updateModel(amnezia::DockerContainer container, const amnezia::XrayProtocolConfig &protocolConfig);
    amnezia::XrayProtocolConfig getProtocolConfig();

signals:
    void changed();
    void draftChanged();
    void invalidFieldRequested();

private:
    void applyInbound(const QString &text);
    void applyServer(const QString &serverName, const QString &port);
    void applyServerConfig(const amnezia::XrayServerConfig &updated);
    void updatePresetsServer();
    void refreshDraftValidation();
    void forgetRemovedPreset();

    XrayPresetsModel *m_presetsModel;
    amnezia::DockerContainer m_container = amnezia::DockerContainer::None;
    amnezia::XrayProtocolConfig m_protocolConfig;
    amnezia::XrayProtocolConfig m_originalProtocolConfig;

    QString m_draft;
    bool m_draftValid = false;
    QList<int> m_draftErrorLines;
    QString m_draftStatus;
    QVariantList m_draftErrors;
};

#endif // XRAYSETTINGSMODEL_H
