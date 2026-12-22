#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStringListModel>
#include <QTest>

class TestDomainRoutingQml : public QObject
{
    Q_OBJECT

private slots:
    /// <summary>Проверяет загрузку страницы, переключатель доменов и ввод маски.</summary>
    void loadPage();
};

void TestDomainRoutingQml::loadPage()
{
    qmlRegisterModule("PageEnum", 1, 0);
    qmlRegisterModule("ContainerProps", 1, 0);
    QQmlEngine engine;
    engine.addImportPath(QStringLiteral(AMNEZIA_QML_ROOT "/Modules"));
    QStringList errors;
    connect(&engine, &QQmlEngine::warnings, &engine, [&errors](const QList<QQmlError> &warnings) {
        for (const QQmlError &warning : warnings) {
            errors.append(warning.toString());
        }
    });

    QQmlComponent fixture(&engine);
    fixture.setData(R"(
import QtQuick
QtObject {
    property int routeMode: 2
    property bool isSplitTunnelingEnabled: true
    property bool dynamicDomainRoutingEnabled: false
    property bool isConnected: false
    property bool isDefaultServerDefaultContainerHasSplitTunneling: false
    property string defaultServerId: "test"
    property int safeAreaTopMargin: 0
    property int safeAreaBottomMargin: 0
    property int imeHeight: 0
    signal finished(string message)
    signal errorOccurred(string errorMessage)
    function isServerFromApi(id) { return false }
    function getLineHeightAppend() { return 0 }
})",
                    QUrl());
    QScopedPointer<QObject> controller(fixture.create());
    QVERIFY2(controller, qPrintable(fixture.errorString()));
    for (const QString &name : { QStringLiteral("IpSplitTunnelingController"), QStringLiteral("ServersUiController"),
                                 QStringLiteral("ConnectionController"), QStringLiteral("PageController"),
                                 QStringLiteral("LanguageUiController") }) {
        engine.rootContext()->setContextProperty(name, controller.data());
    }
    QStringListModel model;
    engine.rootContext()->setContextProperty(QStringLiteral("IpSplitTunnelingModel"), &model);
    QQmlComponent component(
            &engine, QUrl::fromLocalFile(QStringLiteral(AMNEZIA_QML_ROOT "/Pages2/PageSettingsSplitTunneling.qml")));
    QTRY_VERIFY(component.status() != QQmlComponent::Loading);
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    QScopedPointer<QObject> page(component.createWithInitialProperties({ { "width", 380 }, { "height", 680 } }));
    QVERIFY2(page, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(380, 680);
    qobject_cast<QQuickItem *>(page.data())->setParentItem(window.contentItem());
#ifdef Q_OS_WIN
    window.show();
    QTRY_VERIFY(window.isExposed());
#endif
    QCoreApplication::processEvents();
    QObject *toggle = page->findChild<QObject *>(QStringLiteral("domainRoutingSwitch"));
    QVERIFY(toggle);
    auto *row = page->findChild<QQuickItem *>(QStringLiteral("domainRoutingRow"));
    QVERIFY(row);
    QVERIFY(row->parentItem());
    const qreal headerHeight = row->parentItem()->implicitHeight();
    QObject *tooltip = page->findChild<QObject *>(QStringLiteral("domainRoutingTooltip"));
    QVERIFY(tooltip);
    QVERIFY(!tooltip->property("visible").toBool());
    QVERIFY(!toggle->property("checked").toBool());
    QVERIFY(controller->setProperty("dynamicDomainRoutingEnabled", true));
    QTRY_VERIFY(toggle->property("checked").toBool());
    QCoreApplication::processEvents();
    QCOMPARE(row->parentItem()->implicitHeight(), headerHeight);
    QVERIFY(!tooltip->property("visible").toBool());
#ifdef Q_OS_WIN
    QVERIFY(row->isVisible());
    const QPoint rowPoint = row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint();
    QTest::mouseMove(&window, rowPoint);
    QTRY_VERIFY(tooltip->property("opened").toBool());
    QCOMPARE(row->parentItem()->implicitHeight(), headerHeight);
    QTest::mouseMove(&window, QPoint(2, 2));
    QTRY_VERIFY(!tooltip->property("visible").toBool());
#else
    QVERIFY(!row->isVisible());
#endif
    QVERIFY(toggle->setProperty("checked", false));
    QVERIFY(QMetaObject::invokeMethod(toggle, "toggled"));
    QVERIFY(!controller->property("dynamicDomainRoutingEnabled").toBool());

#ifdef Q_OS_WIN
    QVERIFY(page->setProperty("pageEnabled", false));
    QVERIFY(!toggle->property("enabled").toBool());
    QTest::mouseMove(&window, rowPoint);
    QTRY_VERIFY(tooltip->property("opened").toBool());
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, rowPoint);
    QVERIFY(!controller->property("dynamicDomainRoutingEnabled").toBool());
    QTest::mouseMove(&window, QPoint(2, 2));
    QTRY_VERIFY(!tooltip->property("visible").toBool());
#endif

    QObject *panel = page->findChild<QObject *>(QStringLiteral("splitTunnelingAddSitePanel"));
    QVERIFY(panel);
    QObject *field = panel->property("textField").value<QObject *>();
    QVERIFY(field);
    QVERIFY(field->setProperty("text", QStringLiteral("*.example.com")));
    QCoreApplication::processEvents();
    QCOMPARE(page->property("searchPattern").toString(), QStringLiteral(".*\\*\\.example\\.com.*"));
    QVERIFY2(errors.isEmpty(), qPrintable(errors.join('\n')));
}

QTEST_MAIN(TestDomainRoutingQml)
#include "testDomainRoutingQml.moc"
