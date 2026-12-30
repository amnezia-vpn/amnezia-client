#include "testXrayPagesUi.h"
#include "ui/utils/pageEnum.h"

using namespace amnezia;

namespace
{
    const QString kBackup = QStringLiteral("reality-xhttp");
    const QString kOwnDomain = QStringLiteral("tls-raw-vision");
    const QString kStandard = QString::fromLatin1(xrayPresets::defaultPresetId);
}

void TestXrayPagesUi::settingsShowsMatchedPreset()
{
    step(QStringLiteral("checks: stored REALITY RAW Vision server is recognised as the built-in preset, subtitle, "
                        "site and port are shown, Save is disabled"));
    XRAY_LOAD("PageProtocolXraySettings");

    QCOMPARE(m_model->presetId(), QString::fromLatin1(xrayPresets::defaultPresetId));
    QVERIFY(!m_model->presetEdited());
    QCOMPARE(row(QStringLiteral("Preset"))->property("subtitle").toString(), builtinSummary(kStandard));
    QCOMPARE(row(QStringLiteral("Edit config"))->property("subtitle").toString(),
             QStringLiteral("server.json · for advanced users"));
    QCOMPARE(field(QStringLiteral("Masking site"))->property("text").toString(), QStringLiteral("www.example.com"));
    QCOMPARE(field(QStringLiteral("Port"))->property("text").toString(), QStringLiteral("443"));
    QVERIFY(!button(QStringLiteral("Save"))->isEnabled());
}

void TestXrayPagesUi::settingsUnmatchedConfigIsCustom()
{
    step(QStringLiteral("checks: config without a matching built-in preset shows \"Custom config\""));
    storeAndOpen(xraytest::baseConfig(QStringLiteral("mkcp"), QStringLiteral("none"), QString()));
    XRAY_LOAD("PageProtocolXraySettings");

    QCOMPARE(m_model->presetId(), QString());
    QCOMPARE(row(QStringLiteral("Preset"))->property("subtitle").toString(), QStringLiteral("Custom config"));
    QVERIFY(!button(QStringLiteral("Save"))->isEnabled());
}

void TestXrayPagesUi::settingsPresetRowNavigates()
{
    step(QStringLiteral("checks: Preset row opens the presets page"));
    XRAY_LOAD("PageProtocolXraySettings");
    QSignalSpy pages(m_pages, &PageController::goToPage);
    click(row(QStringLiteral("Preset")));

    QCOMPARE(pages.count(), 1);
    QCOMPARE(qvariant_cast<PageLoader::PageEnum>(pages.first().at(0)), PageLoader::PageEnum::PageProtocolXrayPresets);
}

void TestXrayPagesUi::settingsEditRowOpensEditor()
{
    step(QStringLiteral("checks: Edit config row resets the draft and opens the editor"));
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->setDraft(QStringLiteral("{"));
    QSignalSpy pages(m_pages, &PageController::goToPage);
    click(row(QStringLiteral("Edit config")));

    QCOMPARE(pages.count(), 1);
    QCOMPARE(qvariant_cast<PageLoader::PageEnum>(pages.first().at(0)),
             PageLoader::PageEnum::PageProtocolXrayConfigEditor);
    QCOMPARE(m_model->draftText(), m_model->inboundText());
    QVERIFY(!m_model->draftModified());
}

void TestXrayPagesUi::settingsPresetChangeTogglesSave()
{
    step(QStringLiteral("checks: choosing another preset enables Save, choosing the original one disables it"));
    XRAY_LOAD("PageProtocolXraySettings");
    QQuickItem *save = button(QStringLiteral("Save"));
    QQuickItem *preset = row(QStringLiteral("Preset"));
    QVERIFY(save && preset);

    m_model->selectPreset(kBackup);
    QVERIFY(save->isEnabled());
    QCOMPARE(preset->property("subtitle").toString(), builtinSummary(kBackup));

    m_model->selectPreset(kStandard);
    QVERIFY(!m_model->hasUnsavedChanges());
    QVERIFY(!save->isEnabled());
}

void TestXrayPagesUi::settingsEditedPresetSubtitle()
{
    step(QStringLiteral("checks: a JSON edit marks the preset as edited, a port change does not"));
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->setDraft(editedInbound(QStringLiteral("\"port\": 443"), QStringLiteral("\"port\": 8443")));
    QVERIFY(m_model->commitDraft());
    QVERIFY(!m_model->presetEdited());
    QCOMPARE(field(QStringLiteral("Port"))->property("text").toString(), QStringLiteral("8443"));
    QCOMPARE(row(QStringLiteral("Preset"))->property("subtitle").toString(), builtinSummary(kStandard));

    m_model->setDraft(inboundWithFallbacks());
    QVERIFY(m_model->commitDraft());
    QVERIFY(m_model->presetEdited());
    QCOMPARE(row(QStringLiteral("Preset"))->property("subtitle").toString(),
             builtinName(kStandard) + QStringLiteral(" · edited"));
    QVERIFY(button(QStringLiteral("Save"))->isEnabled());
}

void TestXrayPagesUi::settingsServerName()
{
    step(QStringLiteral("checks: the masking site field changes the JSON, a wrong name shows an error and disables "
                        "Save"));
    XRAY_LOAD("PageProtocolXraySettings");
    QQuickItem *site = field(QStringLiteral("Masking site"));
    QQuickItem *save = button(QStringLiteral("Save"));
    QVERIFY(site && save);

    clearAndType(site, QStringLiteral("www.example.org"));
    QCOMPARE(m_model->serverName(), QStringLiteral("www.example.org"));
    QCOMPARE(xrayInbound::templateServerName(xrayInbound::parse(m_model->inboundText())),
             QStringLiteral("www.example.org"));
    QVERIFY(!m_model->presetEdited());
    QVERIFY(save->isEnabled());

    clearAndType(site, QStringLiteral("example"));
    QTest::keyClick(m_window, Qt::Key_Return);
    QCOMPARE(typed("TextFieldType", "headerText", QStringLiteral("Masking site"))->property("errorText").toString(),
             QStringLiteral("Enter a valid domain name"));
    QVERIFY(!save->isEnabled());
}

void TestXrayPagesUi::settingsServerNameOfTlsIsDomain()
{
    step(QStringLiteral("checks: a TLS server shows its own domain instead of the masking site"));
    storeAndOpen(tlsVision());
    XRAY_LOAD("PageProtocolXraySettings");

    QVERIFY(m_model->usesOwnDomain());
    QCOMPARE(m_model->presetId(), kOwnDomain);
    QVERIFY(!m_model->needsDomain(kOwnDomain));
    QCOMPARE(field(QStringLiteral("Domain"))->property("text").toString(), QStringLiteral("www.example.com"));
    QVERIFY(!button(QStringLiteral("Save"))->isEnabled());
}

void TestXrayPagesUi::settingsPort()
{
    step(QStringLiteral("checks: the port field changes the JSON, a wrong port shows an error and disables Save"));
    XRAY_LOAD("PageProtocolXraySettings");
    QQuickItem *port = field(QStringLiteral("Port"));
    QQuickItem *save = button(QStringLiteral("Save"));
    QVERIFY(port && save);

    clearAndType(port, QStringLiteral("8443"));
    QCOMPARE(m_model->port(), QStringLiteral("8443"));
    QCOMPARE(xrayInbound::templatePort(xrayInbound::parse(m_model->inboundText())), 8443);
    QVERIFY(save->isEnabled());

    clearAndType(port, QStringLiteral("70000"));
    QTest::keyClick(m_window, Qt::Key_Return);
    QCOMPARE(typed("TextFieldType", "headerText", QStringLiteral("Port"))->property("errorText").toString(),
             QStringLiteral("Enter a port from 1 to 65535"));
    QVERIFY(!save->isEnabled());
}

void TestXrayPagesUi::settingsFocusesInvalidFieldAfterReturn_data()
{
    QTest::addColumn<QString>("site");
    QTest::addColumn<QString>("port");
    QTest::addColumn<QString>("focused");
    const QString site = QStringLiteral("www.example.com");
    QTest::newRow("empty port") << site << QString() << QStringLiteral("Port");
    QTest::newRow("port out of range") << site << QStringLiteral("70000") << QStringLiteral("Port");
    QTest::newRow("empty site") << QString() << QStringLiteral("443") << QStringLiteral("Masking site");
    QTest::newRow("both empty") << QString() << QString() << QStringLiteral("Masking site");
}

void TestXrayPagesUi::settingsFocusesInvalidFieldAfterReturn()
{
    step(QStringLiteral("checks: Share preset with a wrong field returns to the settings and focuses that field"));
    QFETCH(QString, site);
    QFETCH(QString, port);
    QFETCH(QString, focused);
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->setServerName(site);
    m_model->setPort(port);
    openPage(QStringLiteral("PageProtocolXrayPresets"));
    QSignalSpy closed(m_pages, &PageController::closePage);
    QVERIFY(clickMenuItem(openPageMenu(QStringLiteral("Presets")), QStringLiteral("Share preset")));
    QCOMPARE(closed.count(), 1);
    goBack();

    QQuickItem *invalidField = field(focused);
    QVERIFY(invalidField);
    QTRY_VERIFY(invalidField->hasActiveFocus());
}

void TestXrayPagesUi::settingsFingerprintSavedWithoutServer()
{
    step(QStringLiteral("checks: a new fingerprint is saved on this device, without dialogs and without the server"));
    XRAY_LOAD("PageProtocolXraySettings");
    QCOMPARE(m_model->fingerprint(), QStringLiteral("firefox"));
    click(row(QStringLiteral("Browser fingerprint")));
    QObject *sheet = popup("XrayFingerprintSheet");
    QVERIFY(waitOpened(sheet));
    QTest::qWait(300);
    click(typed("RadioItemType", "text", QStringLiteral("chrome"), popupContent(sheet)));
    QVERIFY(waitClosed(sheet));

    QCOMPARE(row(QStringLiteral("Browser fingerprint"))->property("subtitle").toString(), QStringLiteral("chrome"));
    QVERIFY(!m_model->touchesServer());

    QSignalSpy finished(m_core->m_installUiController, &InstallUiController::updateContainerFinished);
    QSignalSpy pages(m_pages, &PageController::goToPage);
    click(button(QStringLiteral("Save")));
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(pages.count(), 0);
    QCOMPARE(stored().fingerprint, QStringLiteral("chrome"));
    QVERIFY(storedClientConfig().contains(QStringLiteral("\"fingerprint\":\"chrome\"")));
    QVERIFY(!m_model->hasUnsavedChanges());
}

void TestXrayPagesUi::settingsSaveChecksServerFirst()
{
    step(QStringLiteral("checks: Save reads the server before asking anything, a read error opens no dialog"));
    storeAndOpen(realityVision(), QString());
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->selectPreset(kBackup);
    QSignalSpy busy(m_pages, &PageController::showBusyIndicator);
    QSignalSpy pages(m_pages, &PageController::goToPage);
    QSignalSpy errors(m_core->m_installUiController, &InstallUiController::installationErrorOccurred);
    click(button(QStringLiteral("Save")));

    QTRY_COMPARE(errors.count(), 1);
    QCOMPARE(busy.count(), 1);
    QVERIFY(busy.first().at(0).toBool());
    QCOMPARE(pages.count(), 0);
    for (const QString &header : { QStringLiteral("Save settings?"), QStringLiteral("The server has different settings"),
                                   QStringLiteral("Recreate XRay?") })
        QVERIFY(!alert(header)->property("visible").toBool());
}

void TestXrayPagesUi::settingsSaveDialogTexts_data()
{
    QTest::addColumn<int>("people");
    QTest::addColumn<QString>("text");
    QTest::newRow("nobody") << 0 << QStringLiteral("The server configuration will be updated");
    QTest::newRow("three people")
            << 3
            << QStringLiteral("The server configuration will be updated. Everyone you shared this connection with will "
                              "lose access, that is 3 person(s) now. Then “Share” will open so that you can give "
                              "access again");
}

void TestXrayPagesUi::settingsSaveDialogTexts()
{
    step(QStringLiteral("checks: the save dialog names the number of people who lose access"));
    QFETCH(int, people);
    QFETCH(QString, text);
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->selectPreset(kBackup);
    QSignalSpy busy(m_pages, &PageController::showBusyIndicator);
    emit m_core->m_installUiController->xrayServerChecked(false, people);

    QObject *dialog = alert(QStringLiteral("Save settings?"));
    QVERIFY(waitOpened(dialog));
    QCOMPARE(dialog->property("descriptionText").toString(), text);
    QCOMPARE(dialog->property("confirmButtonText").toString(), QStringLiteral("Save"));
    QCOMPARE(busy.count(), 1);
    QVERIFY(!busy.first().at(0).toBool());
}

void TestXrayPagesUi::settingsSaveDialogCancelled()
{
    step(QStringLiteral("checks: Cancel in the save dialog neither saves nor navigates"));
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->selectPreset(kBackup);
    QSignalSpy pages(m_pages, &PageController::goToPage);
    QSignalSpy finished(m_core->m_installUiController, &InstallUiController::updateContainerFinished);
    emit m_core->m_installUiController->xrayServerChecked(false, 0);

    QObject *dialog = alert(QStringLiteral("Save settings?"));
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Cancel")));
    QTest::qWait(300);
    QCOMPARE(pages.count(), 0);
    QCOMPARE(finished.count(), 0);
    QVERIFY(m_model->hasUnsavedChanges());
    QCOMPARE(stored().transport, QStringLiteral("raw"));
}

void TestXrayPagesUi::settingsSaveOpensShareOnlyForPeople_data()
{
    QTest::addColumn<int>("people");
    QTest::addColumn<int>("shareOpened");
    QTest::newRow("nobody") << 0 << 0;
    QTest::newRow("three people") << 3 << 1;
}

void TestXrayPagesUi::settingsSaveOpensShareOnlyForPeople()
{
    step(QStringLiteral("checks: after saving, Share opens for this server only when somebody had access"));
    QFETCH(int, people);
    QFETCH(int, shareOpened);
    storeAndOpen(realityVision(), QString());
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->selectPreset(kBackup);
    emit m_core->m_installUiController->xrayServerChecked(false, people);
    QObject *dialog = alert(QStringLiteral("Save settings?"));
    QVERIFY(waitOpened(dialog));

    QSignalSpy pages(m_pages, &PageController::goToPage);
    QSignalSpy share(m_pages, &PageController::goToPageShare);
    QSignalSpy errors(m_core->m_installUiController, &InstallUiController::installationErrorOccurred);
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Save")));
    QCOMPARE(pages.count(), 1);
    QCOMPARE(qvariant_cast<PageLoader::PageEnum>(pages.first().at(0)), PageLoader::PageEnum::PageSetupWizardInstalling);
    QTRY_COMPARE(errors.count(), 1);
    QCOMPARE(share.count(), 0);

    emit m_core->m_installUiController->updateContainerFinished(QString(), false);
    QCOMPARE(share.count(), shareOpened);
    if (shareOpened) {
        QCOMPARE(share.first().at(0).toString(), m_serverId);
        QCOMPARE(share.first().at(1).toInt(), static_cast<int>(DockerContainer::Xray));
    }
}

void TestXrayPagesUi::settingsServerChangedDialog()
{
    step(QStringLiteral("checks: different settings on the server open a dialog with two choices, Escape keeps the "
                        "edits"));
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->selectPreset(kBackup);
    QSignalSpy pages(m_pages, &PageController::goToPage);
    QSignalSpy busy(m_pages, &PageController::showBusyIndicator);
    emit m_core->m_installUiController->xrayServerChecked(true, 3);

    QObject *dialog = alert(QStringLiteral("The server has different settings"));
    QVERIFY(waitOpened(dialog));
    QVERIFY(dialog->property("descriptionText").toString().contains(QStringLiteral("that is 3 person(s) now")));
    QCOMPARE(dialog->property("cancelButtonText").toString(), QStringLiteral("Take from server"));
    QCOMPARE(dialog->property("confirmButtonText").toString(), QStringLiteral("Save mine"));

    QTest::keyClick(m_window, Qt::Key_Escape);
    QVERIFY(waitClosed(dialog));
    QCOMPARE(pages.count(), 0);
    QCOMPARE(busy.count(), 1);
    QCOMPARE(m_model->presetId(), kBackup);
}

void TestXrayPagesUi::settingsRecreateDialog()
{
    step(QStringLiteral("checks: unreadable server settings offer to recreate XRay, Cancel does nothing, Recreate "
                        "starts saving"));
    storeAndOpen(realityVision(), QString());
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->selectPreset(kBackup);
    QSignalSpy pages(m_pages, &PageController::goToPage);
    QSignalSpy errors(m_core->m_installUiController, &InstallUiController::installationErrorOccurred);
    QObject *dialog = alert(QStringLiteral("Recreate XRay?"));

    emit m_core->m_installUiController->xrayServerUnreadable();
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Cancel")));
    QCOMPARE(pages.count(), 0);

    emit m_core->m_installUiController->xrayServerUnreadable();
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Recreate")));
    QCOMPARE(pages.count(), 1);
    QCOMPARE(qvariant_cast<PageLoader::PageEnum>(pages.first().at(0)), PageLoader::PageEnum::PageSetupWizardInstalling);
    QTRY_COMPARE(errors.count(), 1);
}

void TestXrayPagesUi::settingsResetDialogTexts()
{
    step(QStringLiteral("checks: Reset settings opens the dialog with the design texts"));
    XRAY_LOAD("PageProtocolXraySettings");
    click(button(QStringLiteral("Reset settings")));

    QObject *dialog = alert(QStringLiteral("Reset settings?"));
    QVERIFY(waitOpened(dialog));
    QCOMPARE(dialog->property("descriptionText").toString(),
             QStringLiteral("XRay settings will return to their defaults. To apply them, press “Save”"));
    QCOMPARE(dialog->property("confirmButtonText").toString(), QStringLiteral("Reset"));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Cancel")));
}

void TestXrayPagesUi::settingsResetAccepted()
{
    step(QStringLiteral("checks: Reset restores the preset JSON, port and fingerprint"));
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->setDraft(editedInbound(QStringLiteral("\"port\": 443"), QStringLiteral("\"port\": 8443")));
    QVERIFY(m_model->commitDraft());
    m_model->setFingerprint(QStringLiteral("chrome"));
    QCOMPARE(m_model->port(), QStringLiteral("8443"));

    click(button(QStringLiteral("Reset settings")));
    QObject *dialog = alert(QStringLiteral("Reset settings?"));
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Reset")));

    QCOMPARE(m_model->port(), QStringLiteral("443"));
    QCOMPARE(m_model->fingerprint(), QStringLiteral("firefox"));
    QVERIFY(!m_model->presetEdited());
    QVERIFY(!m_model->hasUnsavedChanges());
    QCOMPARE(row(QStringLiteral("Preset"))->property("subtitle").toString(), builtinSummary(kStandard));
    QVERIFY(!button(QStringLiteral("Save"))->isEnabled());
}

void TestXrayPagesUi::settingsResetCancelled()
{
    step(QStringLiteral("checks: cancelled Reset keeps the edited config"));
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->setDraft(inboundWithFallbacks());
    QVERIFY(m_model->commitDraft());

    click(button(QStringLiteral("Reset settings")));
    QObject *dialog = alert(QStringLiteral("Reset settings?"));
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Cancel")));

    QVERIFY(m_model->presetEdited());
    QVERIFY(m_model->hasUnsavedChanges());
}

void TestXrayPagesUi::settingsResetWithoutSavedDomain()
{
    step(QStringLiteral("checks: Reset drops a domain that was never saved and returns to Standard"));
    QVERIFY(m_model->needsDomain(kOwnDomain));
    m_model->selectPresetWithDomain(kOwnDomain, QStringLiteral("vpn.example.com"));
    QCOMPARE(m_model->serverName(), QStringLiteral("vpn.example.com"));
    QVERIFY(!m_model->needsDomain(kOwnDomain));

    m_model->resetToPreset();
    QCOMPARE(m_model->presetId(), kStandard);
    QVERIFY(m_model->needsDomain(kOwnDomain));
    QVERIFY(!m_model->hasUnsavedChanges());
}

void TestXrayPagesUi::settingsKeyMigrationDialog()
{
    step(QStringLiteral("checks: key migration request closes the installing page and asks a question"));
    XRAY_LOAD("PageProtocolXraySettings");
    XRAY_QUESTIONS(questions);
    QSignalSpy pages(m_pages, &PageController::goToPage);
    QSignalSpy closed(m_pages, &PageController::closePage);
    emit m_core->m_installUiController->xrayKeyMigrationNeedsConfirm(QStringLiteral("MSG"));
    QTest::qWait(50);

    QCOMPARE(closed.count(), 1);
    QCOMPARE(questions.count(), 1);
    QCOMPARE(questions.first().at(0).toString(), QStringLiteral("Recreate XRay with new keys?"));
    QCOMPARE(questions.first().at(1).toString(), QStringLiteral("MSG"));
    QCOMPARE(questions.first().at(2).toString(), QStringLiteral("Continue"));
    QCOMPARE(questions.first().at(3).toString(), QStringLiteral("Cancel"));
    answer(questions, false);
    QCOMPARE(pages.count(), 0);
}

void TestXrayPagesUi::settingsBackButtonClosesPage()
{
    step(QStringLiteral("checks: back arrow closes the page"));
    XRAY_LOAD("PageProtocolXraySettings");
    QSignalSpy closed(m_pages, &PageController::closePage);
    click(iconButton(QStringLiteral("arrow-left.svg")));
    QCOMPARE(closed.count(), 1);
}

void TestXrayPagesUi::settingsBackAsksToDiscard()
{
    step(QStringLiteral("checks: back arrow with unsaved changes asks first"));
    XRAY_LOAD("PageProtocolXraySettings");
    m_model->selectPreset(kBackup);
    QSignalSpy closed(m_pages, &PageController::closePage);

    click(iconButton(QStringLiteral("arrow-left.svg")));
    QObject *dialog = discardDialog();
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Cancel")));
    QCOMPARE(closed.count(), 0);

    click(iconButton(QStringLiteral("arrow-left.svg")));
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Discard")));
    QCOMPARE(closed.count(), 1);
}
