#include <QtTest>
#include <QFontInfo>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSGRendererInterface>

#include "trialfonts.h"

static QStringList s_fontLines;
static QtMessageHandler s_previousHandler = nullptr;

static void keepFontLines(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    if (type == QtInfoMsg && message.startsWith("OP-TRIAL font ")) {
        s_fontLines << message;
    }
    s_previousHandler(type, context, message);
}

class TestKit : public QObject
{
    Q_OBJECT

private slots:
    // Must stay first: the fonts are loaded, and reported, only once in a process
    void fontsLoad()
    {
        s_previousHandler = qInstallMessageHandler(keepFontLines);
        const bool loaded = loadTrialFonts();
        const bool loadedAgain = loadTrialFonts();
        qInstallMessageHandler(s_previousHandler);
        QVERIFY(loaded);
        QVERIFY(loadedAgain);

        const QList<QPair<QString, int>> asked = {{"Figtree 400", QFont::Normal}, {"Figtree 500", QFont::Medium},
                {"Figtree 700", QFont::Bold}, {"Bricolage Grotesque 600", QFont::DemiBold},
                {"Bricolage Grotesque 800", QFont::ExtraBold}};
        QStringList expected;
        for (const auto& font : asked) {
            const QString family = font.first.left(font.first.lastIndexOf(' '));
            expected << QString("OP-TRIAL font %1 -> %2 weight %3").arg(font.first, family).arg(font.second);
        }
        QCOMPARE(s_fontLines, expected);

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

    void arrowKeysMoveFocusAndScroll()
    {
        QQuickView v;
        QSignalSpy warnings(v.engine(), &QQmlEngine::warnings);
        QVERIFY(showKit(v));
        QQuickItem* page = findItem(v.rootObject(), "page");
        QVERIFY(page);
        v.rootObject()->forceActiveFocus();

        const auto press = [&v](Qt::Key key, const QString& expected) {
            QTest::keyClick(&v, key);
            QQuickItem* item = v.activeFocusItem();
            const QString name = item ? item->objectName() : QString();
            if (name != expected) {
                qWarning() << "focus is on" << name << "instead of" << expected;
                return false;
            }
            // The focused control shows the only ring on the page
            if (visibleRings(item) != 1 || visibleRings(v.rootObject()) != 1) {
                qWarning() << "no single focus ring on" << name;
                return false;
            }
            const QRectF rect = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            if (rect.top() < 0 || rect.bottom() > v.height()) {
                qWarning() << name << "is not fully in view" << rect;
                return false;
            }
            return true;
        };
        const auto scrolled = [page] { return page->property("contentY").toReal(); };

        // The first arrow goes to the first tile, whichever it is
        QVERIFY(press(Qt::Key_Down, "tile0"));
        QVERIFY(press(Qt::Key_Right, "tile1"));
        QVERIFY(press(Qt::Key_Right, "tile2"));
        QVERIFY(press(Qt::Key_Right, "tile2"));
        QVERIFY(press(Qt::Key_Left, "tile1"));
        QVERIFY(press(Qt::Key_Down, "amberButton"));
        QVERIFY(press(Qt::Key_Right, "outlineButton"));
        QVERIFY(press(Qt::Key_Left, "amberButton"));
        QVERIFY(press(Qt::Key_Down, "cover1"));
        QCOMPARE(scrolled(), 0.0);

        QVERIFY(press(Qt::Key_Down, "cover4"));
        QVERIFY(scrolled() > 0);
        QVERIFY(v.grabWindow().save(QString("kit-%1-cover.png").arg(backendName())));
        QVERIFY(press(Qt::Key_Down, "cover4"));
        QVERIFY(press(Qt::Key_Up, "cover1"));
        QCOMPARE(scrolled(), 0.0);

        QVERIFY(press(Qt::Key_Left, "cover0"));
        QVERIFY(press(Qt::Key_Down, "cover3"));
        QVERIFY(scrolled() > 0);
        QVERIFY(press(Qt::Key_Up, "cover0"));
        QVERIFY(press(Qt::Key_Up, "choice0"));
        QVERIFY(press(Qt::Key_Left, "switch"));
        QVERIFY(press(Qt::Key_Up, "tile0"));
        QCOMPARE(scrolled(), 0.0);

        QCOMPARE(int(warnings.count()), 0);
    }

    // The app's StackView gives its current page active focus, as this one does
    void takesArrowKeysInsideAStackView()
    {
        QQuickView v;
        QSignalSpy warnings(v.engine(), &QQmlEngine::warnings);
        v.setResizeMode(QQuickView::SizeRootObjectToView);
        v.resize(1280, 800);
        QQmlComponent host(v.engine());
        host.setData("import QtQuick 2.15\n"
                     "import QtQuick.Controls 2.15\n"
                     "StackView {\n"
                     "    focus: true\n"
                     "    initialItem: \"qrc:/trial/TrialKit.qml\"\n"
                     "    onCurrentItemChanged: if (currentItem) currentItem.forceActiveFocus()\n"
                     "}\n", QUrl("qrc:/host.qml"));
        QQuickItem* stack = qobject_cast<QQuickItem*>(host.create());
        QVERIFY2(stack, qPrintable(host.errorString()));
        v.setContent(host.url(), &host, stack);
        v.show();
        v.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&v));

        QTest::keyClick(&v, Qt::Key_Right);
        QVERIFY(v.activeFocusItem());
        QCOMPARE(v.activeFocusItem()->objectName(), QString("tile0"));
        QCOMPARE(int(warnings.count()), 0);
    }

private:
    static QString backendName()
    {
        return qgetenv("QT_QUICK_BACKEND") == "software" ? "software" : "gpu";
    }

    static int visibleRings(QQuickItem* item)
    {
        int count = item->objectName() == "focusRing" && item->isVisible() ? 1 : 0;
        for (QQuickItem* child : item->childItems()) {
            count += visibleRings(child);
        }
        return count;
    }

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
