#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

#include "ui/controllers/qml/focusController.h"

namespace
{
    const QByteArray flickableScene = R"(
import QtQuick

Window {
    width: 400
    height: 360
    visible: true

    Flickable {
        id: flickable
        objectName: "flickable"

        property Item stickyHeader: header

        width: 400
        height: 300
        contentHeight: 1000

        Item {
            id: header
            objectName: "header"
            y: flickable.contentY
            width: 400
            height: 56
            z: 2

            Item { objectName: "headerButton"; y: 4; width: 48; height: 48; activeFocusOnTab: true }
        }

        Item { objectName: "first"; y: 150; width: 400; height: 60; activeFocusOnTab: true }
        Item { objectName: "second"; y: 400; width: 400; height: 60; activeFocusOnTab: true }
        Item { objectName: "last"; y: 900; width: 400; height: 60; activeFocusOnTab: true }
    }

    Item { objectName: "outside"; y: 310; width: 400; height: 40; activeFocusOnTab: true }
}
)";

    const QByteArray listScene = R"(
import QtQuick

Window {
    width: 400
    height: 300
    visible: true

    ListView {
        objectName: "flickable"
        anchors.fill: parent
        cacheBuffer: 0
        model: 50
        delegate: Item {
            required property int index
            objectName: "row" + index
            width: 400
            height: 60
            activeFocusOnTab: true
        }
    }
}
)";
}

class TestFocusController : public QObject
{
    Q_OBJECT

private:
    QQmlApplicationEngine *m_engine = nullptr;
    QQuickWindow *m_window = nullptr;

    void load(const QByteArray &scene)
    {
        m_engine = new QQmlApplicationEngine(this);
        new FocusController(m_engine, m_engine);
        m_engine->loadData(scene);
        QCOMPARE(m_engine->rootObjects().size(), 1);
        m_window = qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
        QVERIFY(m_window);
        m_window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(m_window));
    }

    QQuickItem *item(const QString &name) const
    {
        return findVisualChild(m_window->contentItem(), name);
    }

    static QQuickItem *findVisualChild(QQuickItem *parent, const QString &name)
    {
        const QList<QQuickItem *> children = parent->childItems();
        for (QQuickItem *child : children) {
            if (child->objectName() == name) {
                return child;
            }
            if (QQuickItem *found = findVisualChild(child, name)) {
                return found;
            }
        }
        return nullptr;
    }

    void scrollTo(qreal contentY)
    {
        item("flickable")->setProperty("contentY", contentY);
        QCoreApplication::processEvents();
    }

    qreal contentY() const
    {
        return item("flickable")->property("contentY").toReal();
    }

    void pressFrom(const QString &name, Qt::Key key)
    {
        QQuickItem *start = item(name);
        QVERIFY(start);
        start->forceActiveFocus();
        QCOMPARE(m_window->activeFocusItem(), start);
        QTest::keyClick(m_window, key);
    }

private slots:
    void cleanup()
    {
        delete m_engine;
        m_engine = nullptr;
        m_window = nullptr;
    }

    void focusedItemIsNotHiddenUnderStickyHeader()
    {
        load(flickableScene);
        scrollTo(700);
        pressFrom("last", Qt::Key_Up);
        QCOMPARE(m_window->activeFocusItem(), item("second"));
        QCOMPARE(contentY(), 304.0);
    }

    void firstItemRevealsContentBeginning()
    {
        load(flickableScene);
        scrollTo(304);
        pressFrom("second", Qt::Key_Up);
        QCOMPARE(m_window->activeFocusItem(), item("first"));
        QCOMPARE(contentY(), 0.0);
    }

    void stickyHeaderItemRevealsContentBeginning()
    {
        load(flickableScene);
        scrollTo(700);
        pressFrom("first", Qt::Key_Up);
        QCOMPARE(m_window->activeFocusItem(), item("headerButton"));
        QCOMPARE(contentY(), 0.0);
    }

    void firstItemBelowFirstScreenStaysVisible()
    {
        load(flickableScene);
        item("first")->setY(500);
        item("second")->setY(700);
        scrollTo(700);
        pressFrom("second", Qt::Key_Up);
        QCOMPARE(m_window->activeFocusItem(), item("first"));
        QCOMPARE(contentY(), 404.0);
    }

    void firstItemRevealsBeginningWithoutStickyHeader()
    {
        load(flickableScene);
        item("header")->setVisible(false);
        item("flickable")->setProperty("stickyHeader", QVariant::fromValue<QQuickItem *>(nullptr));
        scrollTo(304);
        pressFrom("second", Qt::Key_Up);
        QCOMPARE(m_window->activeFocusItem(), item("first"));
        QCOMPARE(contentY(), 0.0);
    }

    void itemBelowViewportScrollsIntoView()
    {
        load(flickableScene);
        scrollTo(0);
        pressFrom("first", Qt::Key_Down);
        QCOMPARE(m_window->activeFocusItem(), item("second"));
        QCOMPARE(contentY(), 200.0);
    }

    void listViewDelegateDoesNotJumpToBeginning()
    {
        load(listScene);
        scrollTo(1500);
        QTRY_VERIFY(item("row26"));
        QVERIFY(item("row25"));
        pressFrom("row26", Qt::Key_Up);
        QCOMPARE(m_window->activeFocusItem(), item("row25"));
        QCOMPARE(contentY(), 1500.0);
    }
};

QTEST_MAIN(TestFocusController)
#include "testFocusController.moc"
