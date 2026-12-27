#include <QtTest>
#include <QFontInfo>
#include <QGuiApplication>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSGRendererInterface>

#include "trialfonts.h"

class TestKit : public QObject
{
    Q_OBJECT

private slots:
    void fontsLoad()
    {
        QVERIFY(loadTrialFonts());
        for (int w : {QFont::Normal, QFont::Medium, QFont::Bold}) {
            QFont f("Figtree");
            f.setWeight(QFont::Weight(w));
            QCOMPARE(QFontInfo(f).family(), QString("Figtree"));
            QCOMPARE(int(QFontInfo(f).weight()), w);
        }
        for (int w : {QFont::DemiBold, QFont::ExtraBold}) {
            QFont f("Bricolage Grotesque");
            f.setWeight(QFont::Weight(w));
            QCOMPARE(QFontInfo(f).family(), QString("Bricolage Grotesque"));
            QCOMPARE(int(QFontInfo(f).weight()), w);
        }
    }

    void kitLoads()
    {
        QQuickView v;
        QSignalSpy warnings(v.engine(), &QQmlEngine::warnings);
        QVERIFY(showKit(v));
        QCOMPARE(int(warnings.count()), 0);

        const bool software = qgetenv("QT_QUICK_BACKEND") == "software";
        QCOMPARE(v.rendererInterface()->graphicsApi() == QSGRendererInterface::Software, software);
        QQuickItem* label = findItem(v.rootObject(), "drawingLabel");
        QVERIFY(label);
        QCOMPARE(label->property("text").toString(),
                 QString(software ? "Drawing: software" : "Drawing: GPU"));

        QQuickItem* page = findItem(v.rootObject(), "page");
        QVERIFY(page);
        QVERIFY(page->property("contentHeight").toReal() > page->height());

        QVERIFY(v.grabWindow().save(software ? "kit-software.png" : "kit-gpu.png"));
    }

    void controlsTakeKeyboardFocusAndRespond()
    {
        QQuickView v;
        QSignalSpy warnings(v.engine(), &QQmlEngine::warnings);
        QVERIFY(showKit(v));
        QObject* kit = v.rootObject();

        const auto tabTo = [&v](const char* name) {
            QTest::keyClick(&v, Qt::Key_Tab);
            return v.activeFocusItem() && v.activeFocusItem()->objectName() == name;
        };

        QVERIFY(tabTo("tile0"));
        QVERIFY(tabTo("tile1"));
        QTest::keyClick(&v, Qt::Key_Space);
        QCOMPARE(kit->property("selectedTile").toInt(), 1);
        QVERIFY(tabTo("tile2"));
        QTest::keyClick(&v, Qt::Key_Return);
        QCOMPARE(kit->property("selectedTile").toInt(), 2);

        QVERIFY(tabTo("switch"));
        QTest::keyClick(&v, Qt::Key_Space);
        QCOMPARE(kit->property("switchOn").toBool(), true);
        QTest::keyClick(&v, Qt::Key_Return);
        QCOMPARE(kit->property("switchOn").toBool(), false);

        QVERIFY(tabTo("choice0"));
        QVERIFY(tabTo("choice1"));
        QTest::keyClick(&v, Qt::Key_Space);
        QCOMPARE(kit->property("choice").toInt(), 1);
        QVERIFY(tabTo("choice2"));
        QTest::keyClick(&v, Qt::Key_Enter);
        QCOMPARE(kit->property("choice").toInt(), 2);

        QVERIFY(tabTo("amberButton"));
        QTest::keyClick(&v, Qt::Key_Space);
        QTest::keyClick(&v, Qt::Key_Return);
        QCOMPARE(kit->property("presses").toInt(), 2);
        QVERIFY(tabTo("outlineButton"));
        QTest::keyClick(&v, Qt::Key_Space);
        QCOMPARE(kit->property("presses").toInt(), 0);

        QCOMPARE(int(warnings.count()), 0);
    }

private:
    static bool showKit(QQuickView& v)
    {
        v.setResizeMode(QQuickView::SizeRootObjectToView);
        v.resize(1280, 800);
        v.setSource(QUrl("qrc:/trial/TrialKit.qml"));
        if (v.status() != QQuickView::Ready) {
            return false;
        }
        v.show();
        v.requestActivate();
        return QTest::qWaitForWindowActive(&v);
    }

    // Repeater delegates are not QObject children, so walk the visual tree
    static QQuickItem* findItem(QQuickItem* item, const QString& name)
    {
        if (item->objectName() == name) {
            return item;
        }
        for (QQuickItem* child : item->childItems()) {
            if (QQuickItem* found = findItem(child, name)) {
                return found;
            }
        }
        return nullptr;
    }
};

QTEST_MAIN(TestKit)
#include "tst_kit.moc"
