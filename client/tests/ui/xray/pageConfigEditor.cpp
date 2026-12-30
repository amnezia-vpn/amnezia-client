#include <QAccessible>
#include <QRegularExpression>

#include "testXrayPagesUi.h"

using namespace amnezia;

namespace
{
    QList<int> errorLines(const QQuickItem *editor)
    {
        return editor->property("errorLines").value<QList<int>>();
    }
}

void TestXrayPagesUi::editorShowsDraft()
{
    step(QStringLiteral("checks: editor shows the draft, title, valid status and enabled Done"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");

    QQuickItem *editor = codeEditor();
    QVERIFY(editor);
    QCOMPARE(editor->property("text").toString(), m_model->inboundText());
    QVERIFY(errorLines(editor).isEmpty());
    QVERIFY(typed("NavigationBarType", "title", QStringLiteral("Edit config")));
    QVERIFY(typed("CaptionTextType", "text", QStringLiteral("JSON is valid. XRay core rules are met")));
    QVERIFY(button(QStringLiteral("Done"))->isEnabled());
}

void TestXrayPagesUi::editorTypingBreaksJson()
{
    step(QStringLiteral("checks: typing after the JSON shows a syntax error line and disables Done"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    QQuickItem *editor = codeEditor();
    QQuickItem *area = codeArea(editor);
    QVERIFY(area);

    area->forceActiveFocus();
    QTRY_VERIFY(area->hasActiveFocus());
    area->setProperty("cursorPosition", area->property("length"));
    type(QStringLiteral("x"));

    QVERIFY(m_model->draftModified());
    QVERIFY(!m_model->draftValid());
    QCOMPARE(m_model->draftErrorLines().size(), 1);
    QCOMPARE(errorLines(editor), m_model->draftErrorLines());
    QVERIFY2(m_model->draftStatus().startsWith(QStringLiteral("Line %1:").arg(m_model->draftErrorLines().first())),
             qPrintable(m_model->draftStatus()));
    QVERIFY(typed("CaptionTextType", "text", QStringLiteral("Error 1 of 1")));
    QVERIFY(typed("CaptionTextType", "text", m_model->draftStatus()));
    QVERIFY(!button(QStringLiteral("Done"))->isEnabled());
}

void TestXrayPagesUi::editorMarksEveryErrorLine()
{
    step(QStringLiteral("checks: every line with an error is marked, the status names the first one"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    const QString text = withReplaced(editedInbound(QStringLiteral("\"port\": 443"), QStringLiteral("\"port\": 70000")),
                                      QStringLiteral("\"vless\""), QStringLiteral("\"vmess\""));
    m_model->setDraft(text);

    const QStringList lines = text.split(QLatin1Char('\n'));
    const auto lineOf = [&lines](const QString &fragment) {
        return static_cast<int>(lines.indexOf(QRegularExpression(QStringLiteral(".*%1.*").arg(fragment)))) + 1;
    };
    const QList<int> expected { lineOf(QStringLiteral("70000")), lineOf(QStringLiteral("vmess")) };
    QCOMPARE(m_model->draftErrorLines(), expected);
    QCOMPARE(errorLines(codeEditor()), expected);
    QVERIFY(m_model->draftStatus().startsWith(QStringLiteral("Line %1:").arg(expected.first())));
}

void TestXrayPagesUi::editorArrowsSwitchErrors()
{
    step(QStringLiteral("checks: arrows switch errors in a circle and put the cursor on the line"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    m_model->setDraft(withReplaced(editedInbound(QStringLiteral("\"port\": 443"), QStringLiteral("\"port\": 70000")),
                                   QStringLiteral("\"vless\""), QStringLiteral("\"vmess\"")));
    QQuickItem *editor = codeEditor();
    const QList<int> lines = errorLines(editor);
    QCOMPARE(lines.size(), 2);
    QCOMPARE(editor->property("currentLine").toInt(), lines.first());

    const auto cursorLine = [this, editor] {
        const int position = codeArea(editor)->property("cursorPosition").toInt();
        return static_cast<int>(m_model->draftText().left(position).count(QLatin1Char('\n'))) + 1;
    };
    click(iconButton(QStringLiteral("chevron-down.svg")));
    QVERIFY(typed("CaptionTextType", "text", QStringLiteral("Error 2 of 2")));
    QCOMPARE(editor->property("currentLine").toInt(), lines.last());
    QCOMPARE(cursorLine(), lines.last());

    click(iconButton(QStringLiteral("chevron-down.svg")));
    QVERIFY(typed("CaptionTextType", "text", QStringLiteral("Error 1 of 2")));
    QCOMPARE(cursorLine(), lines.first());

    click(iconButton(QStringLiteral("chevron-up.svg")));
    QCOMPARE(cursorLine(), lines.last());
}

void TestXrayPagesUi::editorArrowsAreLargeAndNamed_data()
{
    QTest::addColumn<QString>("icon");
    QTest::addColumn<QString>("name");
    QTest::newRow("previous") << QStringLiteral("chevron-up.svg") << QStringLiteral("Previous error");
    QTest::newRow("next") << QStringLiteral("chevron-down.svg") << QStringLiteral("Next error");
}

void TestXrayPagesUi::editorArrowsAreLargeAndNamed()
{
    step(QStringLiteral("checks: an arrow takes clicks on 48x48, is drawn as 36x36 and has a screen reader name"));
    QFETCH(QString, icon);
    QFETCH(QString, name);
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    m_model->setDraft(withReplaced(editedInbound(QStringLiteral("\"port\": 443"), QStringLiteral("\"port\": 70000")),
                                   QStringLiteral("\"vless\""), QStringLiteral("\"vmess\"")));

    QQuickItem *arrow = iconButton(icon);
    QVERIFY(arrow);
    polishAncestors(arrow);
    QCOMPARE(arrow->size(), QSizeF(48, 48));
    QCOMPARE(qvariant_cast<QQuickItem *>(arrow->property("background"))->size(), QSizeF(36, 36));
    QAccessibleInterface *accessible = QAccessible::queryAccessibleInterface(arrow);
    QVERIFY(accessible);
    QCOMPARE(accessible->text(QAccessible::Name), name);

    QQuickItem *panel = allOfType("XrayErrorPanel").value(0);
    QVERIFY(panel);
    for (const QPointF &corner : { QPointF(1, 1), QPointF(46, 46) }) {
        const int index = panel->property("currentIndex").toInt();
        QTest::mouseClick(m_window, Qt::LeftButton, {}, arrow->mapToScene(corner).toPoint());
        QCOMPARE(panel->property("currentIndex").toInt(), 1 - index);
    }
}

void TestXrayPagesUi::editorFixButtonRepairsTheText()
{
    step(QStringLiteral("checks: the fix button repairs the current error and enables Done"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    m_model->setDraft(editedInbound(QStringLiteral("\"vless\""), QStringLiteral("\"vmess\"")));

    click(button(QStringLiteral("Replace")));
    QCOMPARE(m_model->draftText(), m_model->inboundText());
    QVERIFY(m_model->draftValid());
    QVERIFY(button(QStringLiteral("Done"))->isEnabled());
}

void TestXrayPagesUi::editorFixMovesCursorToTheNextError()
{
    step(QStringLiteral("checks: after a fix the cursor goes to the next error"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    m_model->setDraft(withReplaced(editedInbound(QStringLiteral("\"port\""), QStringLiteral("\"port1\"")),
                                   QStringLiteral("\"clients\""), QStringLiteral("\"clients1\"")));
    QQuickItem *editor = codeEditor();
    const QList<int> lines = errorLines(editor);
    QCOMPARE(lines.size(), 2);

    click(button(QStringLiteral("Replace")));
    QCOMPARE(errorLines(editor), QList<int> { lines.last() });
    QCOMPARE(editor->property("currentLine").toInt(), lines.last());
    const int position = codeArea(editor)->property("cursorPosition").toInt();
    QCOMPARE(static_cast<int>(m_model->draftText().left(position).count(QLatin1Char('\n'))) + 1, lines.last());
}

void TestXrayPagesUi::editorHidesFixWithoutTheOnlyVariant()
{
    step(QStringLiteral("checks: no fix button when the right value is unknown"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    m_model->setDraft(editedInbound(QStringLiteral("\"port\": 443"), QStringLiteral("\"port\": 70000")));

    QVERIFY(typed("CaptionTextType", "text", QStringLiteral("Error 1 of 1")));
    QVERIFY(!m_model->draftErrors().first().toMap().contains(QStringLiteral("fixLabel")));
    QQuickItem *panel = allOfType("XrayErrorPanel").value(0);
    QVERIFY(panel);
    QVERIFY(visibleOfType("ButtonType", panel).isEmpty());
}

void TestXrayPagesUi::editorRuleErrors_data()
{
    QTest::addColumn<QString>("from");
    QTest::addColumn<QString>("to");
    QTest::addColumn<QString>("fragment");
    QTest::newRow("protocol") << "\"vless\"" << "\"vmess\"" << "Protocol must be vless, not vmess";
    QTest::newRow("port") << "\"port\": 443" << "\"port\": 70000" << "port must be";
    QTest::newRow("client id") << "\"id\": \"@auto\"" << "\"id\": \"@auto1\"" << "clients id must be";
    QTest::newRow("flow") << "xtls-rprx-vision" << "xtls-rprx-direct" << "unknown flow";
    QTest::newRow("decryption") << "\"decryption\": \"none\"" << "\"decryption\": \"none1\"" << "decryption must be";
    QTest::newRow("misspelled key") << "\"decryption\"" << "\"decryption1\"" << "unknown key \"decryption1\"";
    QTest::newRow("security none") << "\"security\": \"reality\"" << "\"security\": \"none\"" << "security none";
}

void TestXrayPagesUi::editorRuleErrors()
{
    step(QStringLiteral("checks: XRay rule violation is reported on its line and disables Done"));
    QFETCH(QString, from);
    QFETCH(QString, to);
    QFETCH(QString, fragment);

    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    const QString text = editedInbound(from, to);
    QVERIFY(text != m_model->inboundText());
    m_model->setDraft(text);

    QQuickItem *editor = codeEditor();
    QCOMPARE(editor->property("text").toString(), text);
    QVERIFY(!m_model->draftValid());
    QVERIFY2(m_model->draftStatus().contains(fragment), qPrintable(m_model->draftStatus()));
    QCOMPARE(errorLines(editor), m_model->draftErrorLines());
    QVERIFY(!errorLines(editor).isEmpty());
    QVERIFY(!button(QStringLiteral("Done"))->isEnabled());
}

void TestXrayPagesUi::editorFormat()
{
    step(QStringLiteral("checks: Format re-indents compact JSON"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    m_model->setDraft(xrayInbound::normalized(m_model->inboundText()));
    QVERIFY(m_model->draftModified());

    click(button(QStringLiteral("Format")));
    QCOMPARE(m_model->draftText(), m_model->inboundText());
    QCOMPARE(codeEditor()->property("text").toString(), m_model->inboundText());
    QVERIFY(!m_model->draftModified());
}

void TestXrayPagesUi::editorFormatRefusesBrokenJson()
{
    step(QStringLiteral("checks: Format on broken JSON shows a hint and keeps the text"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    const QString broken = m_model->inboundText() + QStringLiteral("x");
    m_model->setDraft(broken);
    QSignalSpy notes(m_pages, &PageController::showNotificationMessage);

    click(button(QStringLiteral("Format")));
    QCOMPARE(notes.count(), 1);
    QCOMPARE(notes.first().at(0).toString(), QStringLiteral("Fix the JSON syntax first"));
    QCOMPARE(m_model->draftText(), broken);
}

void TestXrayPagesUi::editorDoneCommits()
{
    step(QStringLiteral("checks: Done applies the draft and closes the editor"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    m_model->setDraft(editedInbound(QStringLiteral("\"port\": 443"), QStringLiteral("\"port\": 8443")));
    QSignalSpy closed(m_pages, &PageController::closePage);

    click(button(QStringLiteral("Done")));
    QCOMPARE(closed.count(), 1);
    QCOMPARE(m_model->port(), QStringLiteral("8443"));
    QVERIFY(!m_model->presetEdited());
    QVERIFY(m_model->hasUnsavedChanges());
}

void TestXrayPagesUi::editorBackWithoutChanges()
{
    step(QStringLiteral("checks: back without edits closes the editor without a dialog"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    QSignalSpy closed(m_pages, &PageController::closePage);

    click(iconButton(QStringLiteral("arrow-left.svg")));
    QCOMPARE(closed.count(), 1);
    QVERIFY(!discardDialog()->property("visible").toBool());
}

void TestXrayPagesUi::editorBackDiscardCancelled()
{
    step(QStringLiteral("checks: back with edits asks to discard, Cancel stays in the editor"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    m_model->setDraft(editedInbound(QStringLiteral("\"port\": 443"), QStringLiteral("\"port\": 8443")));
    QSignalSpy closed(m_pages, &PageController::closePage);
    click(iconButton(QStringLiteral("arrow-left.svg")));

    QObject *dialog = discardDialog();
    QVERIFY(waitOpened(dialog));
    QCOMPARE(dialog->property("headerText").toString(), QStringLiteral("Discard changes?"));
    QCOMPARE(dialog->property("descriptionText").toString(), QStringLiteral("Your edits to the config will be lost"));
    QCOMPARE(dialog->property("confirmButtonText").toString(), QStringLiteral("Discard"));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Cancel")));

    QCOMPARE(closed.count(), 0);
    QVERIFY(m_model->draftModified());
}

void TestXrayPagesUi::editorBackDiscardConfirmed()
{
    step(QStringLiteral("checks: Discard closes the editor and keeps the saved config"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    m_model->setDraft(editedInbound(QStringLiteral("\"port\": 443"), QStringLiteral("\"port\": 8443")));
    QSignalSpy closed(m_pages, &PageController::closePage);
    click(iconButton(QStringLiteral("arrow-left.svg")));

    QObject *dialog = discardDialog();
    QVERIFY(waitOpened(dialog));
    QVERIFY(clickDialogButton(dialog, QStringLiteral("Discard")));

    QCOMPARE(closed.count(), 1);
    QCOMPARE(m_model->port(), QStringLiteral("443"));
    QVERIFY(!m_model->hasUnsavedChanges());
}

void TestXrayPagesUi::editorCopy()
{
    step(QStringLiteral("checks: Copy puts the editor text on the clipboard"));
    m_model->openEditor();
    XRAY_LOAD("PageProtocolXrayConfigEditor");
    QGuiApplication::clipboard()->clear();
    QSignalSpy notes(m_pages, &PageController::showNotificationMessage);

    click(typed("ButtonType", "leftImageSource", QStringLiteral("qrc:/images/controls/copy.svg")));
    QTRY_COMPARE(QGuiApplication::clipboard()->text(), m_model->inboundText());
    QCOMPARE(notes.count(), 1);
    QCOMPARE(notes.first().at(0).toString(), QStringLiteral("Copied"));
}
