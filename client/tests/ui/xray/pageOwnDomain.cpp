#include "testXrayPagesUi.h"

using namespace amnezia;

namespace
{
    const QString kPreset = QStringLiteral("tls-raw-vision");
    const QString kDomain = QStringLiteral("vpn.example.com");
}

void TestXrayPagesUi::ownDomainInvalidName()
{
    step(QStringLiteral("checks: Check domain needs text and refuses a wrong name without a lookup"));
    XRAY_LOAD("PageProtocolXrayOwnDomain");
    m_page->setProperty("presetId", kPreset);
    QQuickItem *check = button(QStringLiteral("Check domain"));
    QVERIFY(check);
    QVERIFY(!check->isEnabled());

    clearAndType(field(QStringLiteral("Domain")), QStringLiteral("example"));
    QVERIFY(check->isEnabled());
    click(check);
    QCOMPARE(typed("TextFieldType", "headerText", QStringLiteral("Domain"))->property("errorText").toString(),
             QStringLiteral("Enter a valid domain name"));
    QVERIFY(check->isEnabled());
    QVERIFY(m_model->needsDomain(kPreset));
}

void TestXrayPagesUi::ownDomainAppliesPreset()
{
    step(QStringLiteral("checks: a confirmed domain selects the preset and returns to the settings"));
    XRAY_LOAD("PageProtocolXrayOwnDomain");
    m_page->setProperty("presetId", kPreset);
    m_page->setProperty("checkedDomain", kDomain);
    QVERIFY(!button(QStringLiteral("Check domain"))->isEnabled());
    QSignalSpy closed(m_pages, &PageController::closePage);
    emit m_core->m_installUiController->domainChecked(kDomain, QString());

    QCOMPARE(closed.count(), 2);
    QCOMPARE(m_model->presetId(), kPreset);
    QCOMPARE(m_model->serverName(), kDomain);
    QVERIFY(m_model->hasUnsavedChanges());
    QCOMPARE(xrayInbound::templateServerName(xrayInbound::parse(m_model->inboundText())), kDomain);
}

void TestXrayPagesUi::ownDomainErrorKeepsPage()
{
    step(QStringLiteral("checks: a failed check shows its error and changes nothing"));
    XRAY_LOAD("PageProtocolXrayOwnDomain");
    m_page->setProperty("presetId", kPreset);
    m_page->setProperty("checkedDomain", kDomain);
    QSignalSpy closed(m_pages, &PageController::closePage);
    emit m_core->m_installUiController->domainChecked(kDomain, QStringLiteral("MSG"));

    QCOMPARE(closed.count(), 0);
    QCOMPARE(typed("TextFieldType", "headerText", QStringLiteral("Domain"))->property("errorText").toString(),
             QStringLiteral("MSG"));
    QCOMPARE(m_model->presetId(), QString::fromLatin1(xrayPresets::defaultPresetId));
}

void TestXrayPagesUi::ownDomainIgnoresReplyAfterBack()
{
    step(QStringLiteral("checks: a reply that comes after leaving the page is ignored"));
    XRAY_LOAD("PageProtocolXrayOwnDomain");
    m_page->setProperty("presetId", kPreset);
    m_page->setProperty("checkedDomain", kDomain);
    QSignalSpy closed(m_pages, &PageController::closePage);
    click(iconButton(QStringLiteral("arrow-left.svg")));
    QCOMPARE(closed.count(), 1);

    emit m_core->m_installUiController->domainChecked(kDomain, QString());
    QCOMPARE(closed.count(), 1);
    QCOMPARE(m_model->presetId(), QString::fromLatin1(xrayPresets::defaultPresetId));
    QVERIFY(m_model->needsDomain(kPreset));
}
