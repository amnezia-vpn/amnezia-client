#include <QRegularExpression>

#include "testXrayPagesUi.h"
#include "ui/utils/pageEnum.h"

using namespace amnezia;

namespace
{
    QQuickItem *ancestorOfType(QQuickItem *item, const char *qmlType)
    {
        QQuickItem *p = item;
        while (p && !QString::fromLatin1(p->metaObject()->className()).startsWith(QLatin1String(qmlType)))
            p = p->parentItem();
        return p;
    }
}

void TestXrayPagesUi::presetsBuiltinList()
{
    step(QStringLiteral("checks: four built-in presets in order, only the current one checked, only the recommended "
                        "one has a badge"));
    XRAY_LOAD("PageProtocolXrayPresets");

    QStringList shown;
    QStringList checked;
    for (QQuickItem *candidate : visibleOfType("RadioItemType")) {
        if (!candidate->property("builtin").toBool())
            continue;
        shown << candidate->property("text").toString();
        if (candidate->property("checked").toBool())
            checked << candidate->property("text").toString();
    }
    QStringList expected;
    for (const XrayPreset &preset : builtins())
        expected << preset.name;
    QCOMPARE(expected.size(), 4);
    QCOMPARE(shown, expected);
    QCOMPARE(checked, QStringList { builtinName(QString::fromLatin1(xrayPresets::defaultPresetId)) });

    const QList<QQuickItem *> badges = visibleOfType("RecommendationBadgeType");
    QCOMPARE(badges.size(), 1);
    QCOMPARE(ancestorOfType(badges.first(), "RadioItemType")->property("text").toString(),
             builtinName(QString::fromLatin1(xrayPresets::defaultPresetId)));
}

void TestXrayPagesUi::presetsBuiltinClickSelects()
{
    step(QStringLiteral("checks: clicking a built-in preset selects it in the model and moves the check"));
    XRAY_LOAD("PageProtocolXrayPresets");
    const QString name = builtinName(QStringLiteral("reality-xhttp"));
    QQuickItem *presetRow = radio(name);
    QVERIFY(presetRow);
    click(presetRow);

    QCOMPARE(m_model->presetId(), QStringLiteral("reality-xhttp"));
    QVERIFY(m_model->hasUnsavedChanges());
    QVERIFY(presetRow->property("checked").toBool());
    QVERIFY(!radio(builtinName(QString::fromLatin1(xrayPresets::defaultPresetId)))->property("checked").toBool());
}

void TestXrayPagesUi::presetsOwnDomainIsAskedOnce()
{
    step(QStringLiteral("checks: a TLS preset opens the domain page, with a known domain it is selected at once"));
    const QString id = QStringLiteral("tls-raw-vision");
    XRAY_LOAD("PageProtocolXrayPresets");
    QSignalSpy pages(m_pages, &PageController::goToPage);
    click(radio(builtinName(id)));

    QCOMPARE(pages.count(), 1);
    QCOMPARE(qvariant_cast<PageLoader::PageEnum>(pages.first().at(0)), PageLoader::PageEnum::PageProtocolXrayOwnDomain);
    QCOMPARE(pages.first().at(2).toMap().value(QStringLiteral("presetId")).toString(), id);
    QCOMPARE(m_model->presetId(), QString::fromLatin1(xrayPresets::defaultPresetId));

    m_model->selectPresetWithDomain(id, QStringLiteral("vpn.example.com"));
    m_model->selectPreset(QString::fromLatin1(xrayPresets::defaultPresetId));
    click(radio(builtinName(id)));
    QCOMPARE(pages.count(), 1);
    QCOMPARE(m_model->presetId(), id);
    QCOMPARE(m_model->serverName(), QStringLiteral("vpn.example.com"));
}

void TestXrayPagesUi::presetsJsonEditsAskBeforeChange()
{
    step(QStringLiteral("checks: choosing a preset after JSON edits asks to discard them"));
    m_model->setDraft(inboundWithFallbacks());
    QVERIFY(m_model->commitDraft());
    XRAY_LOAD("PageProtocolXrayPresets");
    const QString name = builtinName(QStringLiteral("reality-xhttp"));

    click(radio(name));
    QObject *dialog = discardDialog();
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Cancel")));
    QVERIFY(m_model->presetEdited());

    click(radio(name));
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Discard")));
    QCOMPARE(m_model->presetId(), QStringLiteral("reality-xhttp"));
    QVERIFY(!m_model->presetEdited());
}

void TestXrayPagesUi::presetsCustomGroupHiddenWhenEmpty()
{
    step(QStringLiteral("checks: Custom group is hidden without custom presets"));
    XRAY_LOAD("PageProtocolXrayPresets");
    QCOMPARE(m_presets->customCount(), 0);
    QQuickItem *header = typed("BodyTextType", "text", QStringLiteral("Custom"));
    QVERIFY(header);
    QVERIFY(!header->isVisible());
}

void TestXrayPagesUi::presetsCustomListed()
{
    step(QStringLiteral("checks: custom preset is listed outside the card, with its creation date and a menu button"));
    m_presets->addPreset(QStringLiteral("Office"), m_model->inboundText());
    XRAY_LOAD("PageProtocolXrayPresets");

    QVERIFY(typed("BodyTextType", "text", QStringLiteral("Custom"))->isVisible());
    QQuickItem *presetRow = radio(QStringLiteral("Office"));
    QVERIFY(presetRow);
    QVERIFY(presetRow->isVisible());
    QVERIFY(!presetRow->property("checked").toBool());
    const QString createdAt = presetRow->property("subtitle").toString();
    QVERIFY2(QRegularExpression(QStringLiteral("^\\d{1,2} \\S+ \\d{4}, \\d{2}:\\d{2}$")).match(createdAt).hasMatch(),
             qPrintable(createdAt));
    QVERIFY(iconButton(QStringLiteral("more-vertical.svg"), presetRow));
    QVERIFY(ancestorOfType(radio(builtinName(QString::fromLatin1(xrayPresets::defaultPresetId))), "ListGroupType"));
    QVERIFY(!ancestorOfType(presetRow, "ListGroupType"));
}

void TestXrayPagesUi::presetsCustomClickSelects()
{
    step(QStringLiteral("checks: clicking a custom preset applies its JSON"));
    const QString id = m_presets->addPreset(
            QStringLiteral("Office"), editedInbound(QStringLiteral("\"port\": 443"), QStringLiteral("\"port\": 8443")));
    XRAY_LOAD("PageProtocolXrayPresets");
    QQuickItem *presetRow = radio(QStringLiteral("Office"));
    QVERIFY(presetRow);
    click(presetRow);

    QCOMPARE(m_model->presetId(), id);
    QCOMPARE(m_model->port(), QStringLiteral("8443"));
    QVERIFY(presetRow->property("checked").toBool());
}

void TestXrayPagesUi::presetsMenuButtonDoesNotSelect()
{
    step(QStringLiteral("checks: the menu button opens the menu without selecting the preset"));
    m_presets->addPreset(QStringLiteral("Office"), m_model->inboundText());
    XRAY_LOAD("PageProtocolXrayPresets");
    const QString selected = m_model->presetId();
    QQuickItem *presetRow = radio(QStringLiteral("Office"));
    QVERIFY(presetRow);
    QVERIFY(openPresetMenu(QStringLiteral("Office")));
    QCOMPARE(m_model->presetId(), selected);
    QVERIFY(!m_model->hasUnsavedChanges());
    QVERIFY(!presetRow->property("checked").toBool());
}

void TestXrayPagesUi::presetsMenuShareNavigates()
{
    step(QStringLiteral("checks: Share preset in the menu opens the share page for that preset"));
    const QString id = m_presets->addPreset(QStringLiteral("Office"), m_model->inboundText());
    XRAY_LOAD("PageProtocolXrayPresets");
    QObject *menu = openPresetMenu(QStringLiteral("Office"));
    QVERIFY(menu);

    QSignalSpy pages(m_pages, &PageController::goToPage);
    QVERIFY(clickMenuItem(menu, QStringLiteral("Share preset")));

    QCOMPARE(pages.count(), 1);
    QCOMPARE(qvariant_cast<PageLoader::PageEnum>(pages.first().at(0)), PageLoader::PageEnum::PageProtocolXraySharePreset);
    QCOMPARE(pages.first().at(2).toMap().value(QStringLiteral("presetId")).toString(), id);
}

void TestXrayPagesUi::presetsMenuStaysInWindow()
{
    step(QStringLiteral("checks: the menu of the lowest preset opens above its button and is not cut off"));
    for (const char *name : { "First", "Second", "Third", "Lowest" })
        m_presets->addPreset(QString::fromLatin1(name), m_model->inboundText());
    XRAY_LOAD("PageProtocolXrayPresets");
    QObject *menu = openPresetMenu(QStringLiteral("Lowest"));
    QVERIFY(menu);

    QQuickItem *menuButton = iconButton(QStringLiteral("more-vertical.svg"), radio(QStringLiteral("Lowest")));
    const qreal menuTop = menu->property("y").toReal();
    const qreal menuBottom = menuTop + menu->property("height").toReal();
    QVERIFY(menuTop >= 0);
    QVERIFY(menuBottom <= m_window->height());
    QVERIFY(menuBottom <= menuButton->mapToScene(QPointF()).y());
}

void TestXrayPagesUi::presetsPageMenuKeepsRightMargin()
{
    step(QStringLiteral("checks: the page menu ends 16 px before the right edge, in line with the cards"));
    XRAY_LOAD("PageProtocolXrayPresets");
    QObject *menu = openPageMenu(QStringLiteral("Presets"));
    QVERIFY(menu);
    QCOMPARE(menu->property("x").toReal() + menu->property("width").toReal(), m_window->width() - 16.0);
}

void TestXrayPagesUi::presetsRename()
{
    step(QStringLiteral("checks: Rename preset changes the name in the list and in the storage"));
    const QString id = m_presets->addPreset(QStringLiteral("Office"), m_model->inboundText());
    XRAY_LOAD("PageProtocolXrayPresets");
    QVERIFY(clickMenuItem(openPresetMenu(QStringLiteral("Office")), QStringLiteral("Rename preset")));
    QObject *sheet = popup("XraySavePresetSheet", "headerText", QStringLiteral("Rename preset"));
    QVERIFY(waitOpened(sheet));
    QTest::qWait(300);

    QQuickItem *name = input(presetName(popupContent(sheet)));
    QVERIFY(name);
    QCOMPARE(name->property("text").toString(), QStringLiteral("Office"));
    clearAndType(name, QStringLiteral("Home"));
    click(button(QStringLiteral("Save"), popupContent(sheet)));
    QVERIFY(waitClosed(sheet));

    QCOMPARE(m_presets->presetName(id), QStringLiteral("Home"));
    QVERIFY(radio(QStringLiteral("Home")));
    const QList<XrayPreset> saved = xrayPresets::customFromStorage(m_core->m_appSettingsRepository->xrayPresets());
    QCOMPARE(saved.size(), 1);
    QCOMPARE(saved.first().id, id);
    QCOMPARE(saved.first().name, QStringLiteral("Home"));
}

void TestXrayPagesUi::presetsDeleteCancelled()
{
    step(QStringLiteral("checks: Delete preset dialog texts, Cancel keeps the preset"));
    m_presets->addPreset(QStringLiteral("Office"), m_model->inboundText());
    XRAY_LOAD("PageProtocolXrayPresets");
    QVERIFY(clickMenuItem(openPresetMenu(QStringLiteral("Office")), QStringLiteral("Delete preset")));

    QObject *dialog = alert(QStringLiteral("Delete preset?"));
    QVERIFY(waitOpened(dialog));
    QCOMPARE(dialog->property("descriptionText").toString(),
             QStringLiteral("“Office” will be removed from the list. Server settings stay as they are"));
    QCOMPARE(dialog->property("confirmButtonText").toString(), QStringLiteral("Delete"));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Cancel")));

    QCOMPARE(m_presets->customCount(), 1);
}

void TestXrayPagesUi::presetsDeleteConfirmed()
{
    step(QStringLiteral("checks: confirmed Delete removes the preset from the list and the storage"));
    m_presets->addPreset(QStringLiteral("Office"), m_model->inboundText());
    XRAY_LOAD("PageProtocolXrayPresets");
    QVERIFY(clickMenuItem(openPresetMenu(QStringLiteral("Office")), QStringLiteral("Delete preset")));
    QObject *dialog = alert(QStringLiteral("Delete preset?"));
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Delete")));

    QCOMPARE(m_presets->customCount(), 0);
    QVERIFY(xrayPresets::customFromStorage(m_core->m_appSettingsRepository->xrayPresets()).isEmpty());
    QVERIFY(!typed("BodyTextType", "text", QStringLiteral("Custom"))->isVisible());
}

void TestXrayPagesUi::presetsDeleteSelectedFallsBackToBuiltin()
{
    step(QStringLiteral("checks: deleting the selected custom preset selects the matching built-in one and disables "
                        "Save"));
    m_model->saveAsPreset(QStringLiteral("Office"));
    QVERIFY(m_model->hasUnsavedChanges());
    XRAY_LOAD("PageProtocolXrayPresets");
    QVERIFY(clickMenuItem(openPresetMenu(QStringLiteral("Office")), QStringLiteral("Delete preset")));
    QObject *dialog = alert(QStringLiteral("Delete preset?"));
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Delete")));

    QCOMPARE(m_model->presetId(), QString::fromLatin1(xrayPresets::defaultPresetId));
    QCOMPARE(m_model->presetName(), builtinName(QString::fromLatin1(xrayPresets::defaultPresetId)));
    QVERIFY(!m_model->hasUnsavedChanges());
    QVERIFY(radio(builtinName(QString::fromLatin1(xrayPresets::defaultPresetId)))->property("checked").toBool());
}

void TestXrayPagesUi::presetsImportRowNavigates()
{
    step(QStringLiteral("checks: Import preset row opens the import page"));
    XRAY_LOAD("PageProtocolXrayPresets");
    QSignalSpy pages(m_pages, &PageController::goToPage);
    click(row(QStringLiteral("Import preset")));

    QCOMPARE(pages.count(), 1);
    QCOMPARE(qvariant_cast<PageLoader::PageEnum>(pages.first().at(0)),
             PageLoader::PageEnum::PageProtocolXrayImportPreset);
}

void TestXrayPagesUi::presetsShareCurrentNavigates()
{
    step(QStringLiteral("checks: Share preset in the page menu opens the share page without a preset id"));
    XRAY_LOAD("PageProtocolXrayPresets");
    QObject *menu = openPageMenu(QStringLiteral("Presets"));
    QVERIFY(menu);
    QSignalSpy pages(m_pages, &PageController::goToPage);
    QVERIFY(clickMenuItem(menu, QStringLiteral("Share preset")));

    QCOMPARE(pages.count(), 1);
    QCOMPARE(qvariant_cast<PageLoader::PageEnum>(pages.first().at(0)), PageLoader::PageEnum::PageProtocolXraySharePreset);
    QCOMPARE(pages.first().at(2).toMap().value(QStringLiteral("presetId")).toString(), QString());
}

void TestXrayPagesUi::presetsSaveAsSheet()
{
    step(QStringLiteral("checks: Save as preset sheet opens with an empty name and stores a custom preset"));
    XRAY_LOAD("PageProtocolXrayPresets");
    QSignalSpy notes(m_pages, &PageController::showNotificationMessage);
    QVERIFY(clickMenuItem(openPageMenu(QStringLiteral("Presets")), QStringLiteral("Save as preset")));
    QObject *sheet = popup("XraySavePresetSheet", "headerText", QStringLiteral("Save as preset"));
    QVERIFY(waitOpened(sheet));
    QTest::qWait(300);

    QQuickItem *name = input(presetName(popupContent(sheet)));
    QVERIFY(name);
    QCOMPARE(name->property("text").toString(), QString());
    clearAndType(name, QStringLiteral("Office"));
    click(button(QStringLiteral("Save"), popupContent(sheet)));
    QVERIFY(waitClosed(sheet));

    const QStringList ids = customIds();
    QCOMPARE(ids.size(), 1);
    QCOMPARE(m_presets->presetName(ids.first()), QStringLiteral("Office"));
    QCOMPARE(xrayInbound::normalized(m_presets->presetJson(ids.first())),
             xrayInbound::normalized(m_model->inboundText()));
    QCOMPARE(xrayPresets::customFromStorage(m_core->m_appSettingsRepository->xrayPresets()).size(), 1);
    QCOMPARE(notes.count(), 1);
    QCOMPARE(notes.first().at(0).toString(), QStringLiteral("Preset saved"));
}

void TestXrayPagesUi::presetsSaveAsSheetNeedsName()
{
    step(QStringLiteral("checks: Save as preset sheet disables Save for a blank name"));
    XRAY_LOAD("PageProtocolXrayPresets");
    QVERIFY(clickMenuItem(openPageMenu(QStringLiteral("Presets")), QStringLiteral("Save as preset")));
    QObject *sheet = popup("XraySavePresetSheet", "headerText", QStringLiteral("Save as preset"));
    QVERIFY(waitOpened(sheet));
    QTest::qWait(300);

    QQuickItem *save = button(QStringLiteral("Save"), popupContent(sheet));
    QVERIFY(save);
    QVERIFY(!save->isEnabled());
    clearAndType(input(presetName(popupContent(sheet))), QStringLiteral("   "));
    QVERIFY(!save->isEnabled());
    QCOMPARE(m_presets->customCount(), 0);
}

void TestXrayPagesUi::presetsSaveAsRefusesTakenName_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("built-in") << builtinName(QString::fromLatin1(xrayPresets::defaultPresetId));
    QTest::newRow("custom") << QStringLiteral("Office");
    QTest::newRow("custom with spaces") << QStringLiteral(" Office ");
    QTest::newRow("custom in another case") << QStringLiteral("oFFICE");
}

void TestXrayPagesUi::presetsSaveAsRefusesTakenName()
{
    step(QStringLiteral("checks: Save as preset refuses a name from the list and accepts another one"));
    QFETCH(QString, name);
    m_presets->addPreset(QStringLiteral("Office"), m_model->inboundText());
    XRAY_LOAD("PageProtocolXrayPresets");
    QVERIFY(clickMenuItem(openPageMenu(QStringLiteral("Presets")), QStringLiteral("Save as preset")));
    QObject *sheet = popup("XraySavePresetSheet", "headerText", QStringLiteral("Save as preset"));
    QVERIFY(waitOpened(sheet));
    QTest::qWait(300);

    QQuickItem *nameField = presetName(popupContent(sheet));
    QQuickItem *save = button(QStringLiteral("Save"), popupContent(sheet));
    clearAndType(input(nameField), name);
    QCOMPARE(nameField->property("errorText").toString(), QStringLiteral("This name already exists. Enter another one"));
    QVERIFY(!save->isEnabled());

    type(QStringLiteral("2"));
    QCOMPARE(nameField->property("errorText").toString(), QString());
    QVERIFY(save->isEnabled());
}

void TestXrayPagesUi::presetsReturnToInvalidField_data()
{
    QTest::addColumn<QString>("item");
    QTest::addColumn<QString>("site");
    QTest::addColumn<QString>("port");
    for (const char *item : { "Save as preset", "Share preset" }) {
        const QString text = QString::fromLatin1(item);
        QTest::addRow("%s, empty port", item) << text << QStringLiteral("www.example.com") << QString();
        QTest::addRow("%s, port out of range", item)
                << text << QStringLiteral("www.example.com") << QStringLiteral("70000");
        QTest::addRow("%s, empty site", item) << text << QString() << QStringLiteral("443");
    }
}

void TestXrayPagesUi::presetsReturnToInvalidField()
{
    step(QStringLiteral("checks: saving or sharing a preset with a wrong site or port goes back to the settings"));
    QFETCH(QString, item);
    QFETCH(QString, site);
    QFETCH(QString, port);
    m_model->setServerName(site);
    m_model->setPort(port);
    XRAY_LOAD("PageProtocolXrayPresets");
    QSignalSpy closed(m_pages, &PageController::closePage);
    QSignalSpy pages(m_pages, &PageController::goToPage);
    QSignalSpy requested(m_model, &XraySettingsModel::invalidFieldRequested);
    QVERIFY(clickMenuItem(openPageMenu(QStringLiteral("Presets")), item));

    QCOMPARE(pages.count(), 0);
    QCOMPARE(requested.count(), 1);
    QCOMPARE(closed.count(), 1);
    QObject *sheet = popup("XraySavePresetSheet", "headerText", QStringLiteral("Save as preset"));
    QVERIFY(sheet);
    QVERIFY(!sheet->property("visible").toBool());
    QCOMPARE(m_presets->customCount(), 0);
}

void TestXrayPagesUi::presetsRenameRefusesTakenName()
{
    step(QStringLiteral("checks: Rename preset accepts its own name and refuses the name of another preset"));
    m_presets->addPreset(QStringLiteral("Office"), m_model->inboundText());
    m_presets->addPreset(QStringLiteral("Home"), m_model->inboundText());
    XRAY_LOAD("PageProtocolXrayPresets");
    QVERIFY(clickMenuItem(openPresetMenu(QStringLiteral("Office")), QStringLiteral("Rename preset")));
    QObject *sheet = popup("XraySavePresetSheet", "headerText", QStringLiteral("Rename preset"));
    QVERIFY(waitOpened(sheet));
    QTest::qWait(300);

    QQuickItem *nameField = presetName(popupContent(sheet));
    QQuickItem *save = button(QStringLiteral("Save"), popupContent(sheet));
    QVERIFY(save->isEnabled());
    clearAndType(input(nameField), QStringLiteral("Home"));
    QCOMPARE(nameField->property("errorText").toString(), QStringLiteral("This name already exists. Enter another one"));
    QVERIFY(!save->isEnabled());
}

void TestXrayPagesUi::presetsAvailableName()
{
    step(QStringLiteral("checks: a taken name gets a number that fits the length limit"));
    QCOMPARE(m_presets->availableName(QStringLiteral(" Office "), 60), QStringLiteral("Office"));
    m_presets->addPreset(QStringLiteral("Office"), m_model->inboundText());
    QCOMPARE(m_presets->availableName(QStringLiteral("Office"), 60), QStringLiteral("Office (2)"));
    QCOMPARE(m_presets->availableName(QStringLiteral("office"), 60), QStringLiteral("office (2)"));
    m_presets->addPreset(QStringLiteral("Office (2)"), m_model->inboundText());
    QCOMPARE(m_presets->availableName(QStringLiteral("Office"), 60), QStringLiteral("Office (3)"));
    QCOMPARE(m_presets->availableName(QStringLiteral("Office"), 6), QStringLiteral("Of (2)"));
}
