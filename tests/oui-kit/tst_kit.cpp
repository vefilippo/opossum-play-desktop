#include <QtTest>
#include <QAccessible>
#include <QDesktopServices>
#include <QDirIterator>
#include <QFontInfo>
#include <QJSValue>
#include <QPainter>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSGRendererInterface>
#include <QStyleHints>

#include <algorithm>
#include <functional>

#include "appfonts.h"
#include "longerlanguage.h"
#include "nothingcut.h"
#include "quietwindow.h"

// A quoted #RGB, #ARGB, #RRGGBB or #AARRGGBB
static const QRegularExpression k_ColourCode("[\"']#(?:[0-9A-Fa-f]{3,4}|[0-9A-Fa-f]{6}|[0-9A-Fa-f]{8})[\"']");


// Everything Qt and QML complained about since the last test. No test may cause any.
static QStringList g_Warnings;
static QtMessageHandler g_TestLibHandler;

static void collectWarnings(QtMsgType type, const QMessageLogContext& context, const QString& text)
{
    if (type != QtDebugMsg && type != QtInfoMsg) {
        g_Warnings += text;
    }
    g_TestLibHandler(type, context, text);
}

// What KitMessage asks of the computer
class FakeSystemProperties : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool hasBrowser READ hasBrowser CONSTANT)

public:
    inline static bool s_HasBrowser = true;
    bool hasBrowser() const { return s_HasBrowser; }
};

// A window with QML in it
class Stage
{
public:
    enum Kind { View, AppWindow };

    // The body goes into an item called "host", with a "log" to write to. No apostrophes or double
    // slashes in it: moc trips over them.
    explicit Stage(const QByteArray& body, QSize size = {800, 600}, Kind kind = View)
        : m_Component(&m_Engine)
    {
        const QByteArray qml = "import QtQuick 2.15\n"
                               "import QtQuick.Templates 2.15 as T\n"
                               "import QtQuick.Window 2.15\n"
                               "import \"qrc:/gui/kit\"\n"
                             + QByteArray(kind == View ? "Rectangle" : "T.ApplicationWindow")
                             + " { id: host; color: Theme.bg; property string log\n"
                               "width: " + QByteArray::number(size.width())
                             + "; height: " + QByteArray::number(size.height()) + "\n" + body + "\n}\n";
        m_Component.setData(qml, QUrl("qrc:/stage.qml"));
        create(kind);
    }

    explicit Stage(const QUrl& file)
        : m_Component(&m_Engine, file)
    {
        create(View);
    }

    ~Stage()
    {
        delete window;
    }

    bool ready() const { return window && window->contentItem()->hasActiveFocus(); }
    QString error() const { return m_Component.errorString(); }

    QString takeLog()
    {
        const QString log = host->property("log").toString();
        host->setProperty("log", QString());
        return log;
    }

    // Positioners place their items just before a frame is drawn
    QImage settle()
    {
        QImage picture;
        for (int i = 0; i < 3; i++) {
            QCoreApplication::processEvents();
            picture = window->grabWindow();
        }
        return picture;
    }

    QQuickItem* find(const std::function<bool(QQuickItem*)>& matches, QQuickItem* root = nullptr) const
    {
        root = root ? root : window->contentItem();
        if (matches(root)) {
            return root;
        }
        const QList<QQuickItem*> children = root->childItems();
        for (QQuickItem* child : children) {
            if (QQuickItem* found = find(matches, child)) {
                return found;
            }
        }
        return nullptr;
    }

    QQuickItem* item(const QString& name) const
    {
        return find([&](QQuickItem* item) { return item->objectName() == name; });
    }

    // A control by what is written on it
    QQuickItem* control(const QString& text, QQuickItem* root = nullptr) const
    {
        return find([&](QQuickItem* item) {
            return item->isVisible() && item->activeFocusOnTab() && item->property("text").toString() == text;
        }, root);
    }

    QObject* object(const char* name) const { return host->findChild<QObject*>(name); }

    void open(const char* name)
    {
        QMetaObject::invokeMethod(object(name), "open");
        settle();
    }

    // A closed one isn't in the window
    bool menuIsOpen() const { return item("menuList") && item("menuList")->isVisible(); }

    void focus(QQuickItem* item) { item->forceActiveFocus(Qt::TabFocusReason); }
    QQuickItem* focused() const { return window->activeFocusItem(); }
    QString focusedText() const { return focused() ? focused()->property("text").toString() : QString(); }
    QString focusedName() const { return focused() ? focused()->objectName() : QString(); }

    void key(Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
    {
        QTest::keyClick(window, key, modifiers);
    }

    void type(const char* text)
    {
        for (; *text; text++) {
            QTest::keyClick(window, *text);
        }
    }

    void repeatKey(Qt::Key key)
    {
        for (QEvent::Type type : {QEvent::KeyRelease, QEvent::KeyPress}) {
            QKeyEvent event(type, key, Qt::NoModifier, QString(), true);
            QCoreApplication::sendEvent(window, &event);
        }
    }

    void click(QQuickItem* item)
    {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, rect(item).center().toPoint());
    }

    // As when another program becomes the active one, and this one again
    void setActive(bool active)
    {
        QFocusEvent event(active ? QEvent::FocusIn : QEvent::FocusOut, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(window, &event);
        settle();
    }

    // By mouse or by touch
    void press(QPoint point, bool touch)
    {
        if (touch) {
            QTest::touchEvent(window, touchScreen()).press(0, point, window);
        } else {
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point);
        }
    }

    void move(QPoint point, bool touch)
    {
        if (touch) {
            QTest::touchEvent(window, touchScreen()).move(0, point, window);
        } else {
            QTest::mouseMove(window, point);
        }
    }

    void release(QPoint point, bool touch)
    {
        if (touch) {
            QTest::touchEvent(window, touchScreen()).release(0, point, window);
        } else {
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point);
        }
    }

    static QRectF rect(const QQuickItem* item)
    {
        return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    }

    bool hasRing(QQuickItem* control) const
    {
        QQuickItem* ring = find([](QQuickItem* item) { return item->objectName() == "focusRing"; }, control);
        return ring && ring->isVisible();
    }

    QQuickWindow* window = nullptr;
    QObject* host = nullptr;

private:
    static auto touchScreen() -> decltype(QTest::createTouchDevice())
    {
        static auto* device = QTest::createTouchDevice();
        return device;
    }

    void create(Kind kind)
    {
        host = m_Component.isReady() ? m_Component.create() : nullptr;
        if (!host) {
            return;
        }
        if (kind == View) {
            QQuickView* view = new QQuickView(&m_Engine, nullptr);
            view->setContent(m_Component.url(), &m_Component, host);
            window = view;
        } else {
            window = qobject_cast<QQuickWindow*>(host);
        }
        if (showQuietly(window)) {
            settle();
        }
    }

    QQmlEngine m_Engine;
    QQmlComponent m_Component;
};

class TestKit : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        g_TestLibHandler = qInstallMessageHandler(collectWarnings);
        // As in the app
        qputenv("QSG_RENDER_LOOP", "basic");
        // Direct3D waits up to a second for each frame that is grabbed but not shown
        qputenv("QT_D3D_MAX_FRAME_LATENCY", "0");
        // The active window loses the focus and the mouse when another program takes over
        connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [](QWindow* window) {
            if (window && QGuiApplication::platformName() != "offscreen") {
                g_Warnings += "A test window became the active one";
            }
        });
        qmlRegisterSingletonType<FakeSystemProperties>("SystemProperties", 1, 0, "SystemProperties",
            [](QQmlEngine*, QJSEngine*) -> QObject* { return new FakeSystemProperties; });
        // For the pictures and the text sizes
        QVERIFY(loadAppFonts());
    }

    void cleanup()
    {
        const QStringList warnings = g_Warnings;
        g_Warnings.clear();
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }

    void fontsLoad()
    {
        QVERIFY(loadAppFonts());

        const struct {
            const char* family;
            QFont::Weight weight;
        } asked[] = {{"Figtree", QFont::Normal}, {"Figtree", QFont::Medium}, {"Figtree", QFont::Bold},
                     {"Bricolage Grotesque", QFont::DemiBold}, {"Bricolage Grotesque", QFont::ExtraBold}};
        for (const auto& wanted : asked) {
            QFont font(wanted.family);
            font.setWeight(wanted.weight);
            const QFontInfo info(font);
            QCOMPARE(info.family(), QString(wanted.family));
            QCOMPARE(int(info.weight()), int(wanted.weight));
        }
    }

    void themeValues()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQuick 2.15\n"
                          "import \"qrc:/gui/kit\"\n"
                          "Item {\n"
                          "    property QtObject theme: Theme\n"
                          "    property color onAccentSeen: Theme.onAccent\n"
                          "}\n", QUrl("qrc:/host.qml"));
        QScopedPointer<QObject> item(component.create());
        QVERIFY2(item, qPrintable(component.errorString()));
        QObject* theme = item->property("theme").value<QObject*>();
        QVERIFY(theme);
        const auto colour = [theme](const char* name) { return theme->property(name).value<QColor>(); };

        QCOMPARE(colour("bg"), QColor("#1D0F1D"));
        QCOMPARE(colour("surface"), QColor("#2A172A"));
        QCOMPARE(colour("surface2"), QColor("#3B1F3A"));
        QCOMPARE(colour("border"), QColor("#55354F"));
        QCOMPARE(colour("borderStrong"), QColor("#8E7A88"));
        QCOMPARE(colour("text"), QColor("#FBF4E9"));
        QCOMPARE(colour("textMuted"), QColor("#C4B2BD"));
        QCOMPARE(colour("accent"), QColor("#F2A33A"));
        QCOMPARE(colour("onAccent"), QColor("#1D0F1D"));
        QCOMPARE(item->property("onAccentSeen").value<QColor>(), QColor("#1D0F1D"));
        QCOMPARE(colour("danger"), QColor("#FF8F4D"));

        QCOMPARE(theme->property("radiusCard").toInt(), 20);
        QCOMPARE(theme->property("radiusControl").toInt(), 12);
        QCOMPARE(theme->property("focusWidth").toInt(), 3);
        QCOMPARE(theme->property("motion").toInt(), 180);
        QCOMPARE(theme->property("headingFont").toString(), QString("Bricolage Grotesque"));
        QCOMPARE(theme->property("bodyFont").toString(), QString("Figtree"));
    }

    // The software runs must draw in software and the others on the GPU
    void drawsAsAsked()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQuick 2.15\n"
                          "import QtQuick.Window 2.15\n"
                          "Window {\n"
                          "    width: 200; height: 100\n"
                          "    property int api: probe.GraphicsInfo.api\n"
                          "    Item { id: probe }\n"
                          "}\n", QUrl("qrc:/host.qml"));
        QScopedPointer<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        QQuickWindow* window = qobject_cast<QQuickWindow*>(object.data());
        QVERIFY(window);
        QVERIFY(showQuietly(window));
        QTRY_VERIFY(window->property("api").toInt() != QSGRendererInterface::Unknown);

        const int api = window->property("api").toInt();
        qInfo("GraphicsInfo.api %d on platform %s", api, qPrintable(QGuiApplication::platformName()));
        QCOMPARE(api == QSGRendererInterface::Software, qgetenv("QT_QUICK_BACKEND") == "software");
        QVERIFY(isOutOfSight(window));
        QCOMPARE(window->type(), Qt::Tool);
        QVERIFY(window->screen());
        QCOMPARE(window->effectiveDevicePixelRatio(), window->screen()->devicePixelRatio());
    }

    void noColoursOutsideTheme()
    {
        const QString theme = QFINDTESTDATA("../../app/gui/kit/Theme.qml");
        QVERIFY(!theme.isEmpty());
        // Proves that the pattern finds the colours it is there to catch
        QString text;
        QVERIFY(read(theme, text));
        QVERIFY(k_ColourCode.match(text).hasMatch());

        const QDir gui(QFileInfo(theme).dir().filePath(".."));
        for (const char* folder : {"kit", "settings", "streammenu"}) {
            // gui/settings arrives with the Settings page
            if (!gui.exists(folder)) {
                QCOMPARE(QString(folder), QString("settings"));
                continue;
            }
            QDirIterator files(gui.filePath(folder), {"*.qml", "*.js"}, QDir::Files, QDirIterator::Subdirectories);
            while (files.hasNext()) {
                const QString path = files.next();
                if (files.fileName() == "Theme.qml") {
                    continue;
                }
                QVERIFY2(read(path, text), qPrintable("Can't open " + path));
                const QRegularExpressionMatch match = k_ColourCode.match(text);
                QVERIFY2(!match.hasMatch(), qPrintable(path + " has " + match.captured()));
            }
        }
    }

    // Also saves the pictures to look at beside the mockup
    void galleryLoadsWithoutWarnings()
    {
        Stage stage(QUrl::fromLocalFile(QFINDTESTDATA("Gallery.qml")));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* page = stage.item("page");
        QVERIFY(page);

        // Every kind of control with the focus, cut out one below the other
        QImage sheet(700, 13 * 80, QImage::Format_RGB32);
        sheet.fill(QColor("#1D0F1D"));
        QPainter painter(&sheet);
        int row = 0;
        const auto show = [&](QQuickItem* item) {
            QVERIFY(item);
            stage.focus(item);
            const QImage all = stage.settle();
            QVERIFY(stage.hasRing(item));
            const qreal scale = qreal(all.width()) / stage.window->width();
            const QRectF around = Stage::rect(item).adjusted(-40, -20, 40, 20);
            painter.drawImage(QPoint(0, row++ * 80), all.copy(QRectF(around.topLeft() * scale, around.size() * scale).toRect()));
        };
        show(stage.item("nav0"));
        show(stage.item("nav2"));
        show(stage.control("1080p"));
        show(stage.control("1440p"));
        for (const char* name : {"bitrate", "test", "hdr", "vsync", "primary", "danger", "dangerPrimary", "field", "language"}) {
            show(stage.item(name));
        }
        painter.end();
        save(sheet, "focus");

        stage.focus(stage.item("bitrate"));
        save(stage.settle(), "top");
        stage.focus(stage.item("language"));
        save(stage.settle(), "bottom");

        stage.key(Qt::Key_Return);
        save(stage.settle(), "select");
        stage.key(Qt::Key_Escape);

        for (Qt::Key key : {Qt::Key_Menu, Qt::Key_Return}) {
            stage.focus(stage.item("more"));
            stage.key(key);
            stage.key(Qt::Key_Down);
            save(stage.settle(), key == Qt::Key_Menu ? "menuAtPoint" : "menu");
            stage.key(Qt::Key_Escape);
        }

        for (const char* name : {"customDialog", "dangerDialog", "busyDialog"}) {
            stage.open(name);
            save(stage.settle(), name);
            stage.key(Qt::Key_Escape);
        }
    }

    // The value shown is the caller's, whatever is pressed
    void controlledValues()
    {
        Stage stage(R"(
            Column {
                KitSwitch { objectName: "switch"; onToggled: (on) => host.log += "toggled " + on + ";" }
                KitSlider { objectName: "slider"; from: 0; to: 10; step: 1; value: 5; onMoved: (value) => host.log += value + ";" }
                KitChoice { objectName: "choice"; options: [{ label: "A", value: 1 }, { label: "B", value: 2 }]; value: 1
                            onChosen: (value) => host.log += value + ";" }
                KitSelect { objectName: "select"; options: [{ label: "C", value: 1 }, { label: "D", value: 2 }]; value: 1
                            onChosen: (value) => host.log += value + ";" }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* item = stage.item("switch");
        stage.click(item);
        QCOMPARE(stage.takeLog(), QString("toggled true;"));
        QCOMPARE(item->property("checked").toBool(), false);
        for (Qt::Key key : {Qt::Key_Space, Qt::Key_Return, Qt::Key_Enter}) {
            stage.key(key);
            QCOMPARE(stage.takeLog(), QString("toggled true;"));
            QCOMPARE(item->property("checked").toBool(), false);
        }

        stage.click(stage.control("B"));
        QCOMPARE(stage.takeLog(), QString("2;"));
        QCOMPARE(stage.item("choice")->property("value").toInt(), 1);

        stage.focus(stage.item("slider"));
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.takeLog(), QString("6;"));
        QCOMPARE(stage.item("slider")->property("value").toInt(), 5);

        stage.focus(stage.item("select"));
        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("2;"));
        QCOMPARE(stage.item("select")->property("value").toInt(), 1);
        QCOMPARE(stage.focusedText(), QString("C"));
    }

    // Its small move is for changes only
    void switchStartsInPlace()
    {
        Stage stage(R"(
            KitSwitch { objectName: "switch"; checked: true })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const QRectF knob = Stage::rect(stage.item("knob"));
        QCOMPARE(knob.x(), 24.0);
        QCOMPARE(knob.y(), 4.0);
        stage.item("switch")->setProperty("checked", false);
        QTRY_COMPARE(Stage::rect(stage.item("knob")).x(), 4.0);
    }

    void choiceNeedsAPress()
    {
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                KitChoice {
                    options: [{ label: "A", value: "a" }, { label: "B", value: 2 }, { label: "C", value: "2" }]
                    value: "2"
                    onChosen: (value) => host.log += typeof value + " " + value + ";"
                }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.control("A"));
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.focusedText(), QString("B"));
        QCOMPARE(stage.takeLog(), QString());
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("number 2;"));

        // Compared with ===, so only the text "2" is the chosen one
        QCOMPARE(stage.control("B")->property("chosen").toBool(), false);
        QCOMPARE(stage.control("C")->property("chosen").toBool(), true);

        // Pressing the current one says so again
        stage.key(Qt::Key_Right);
        stage.key(Qt::Key_Space);
        QCOMPARE(stage.takeLog(), QString("string 2;"));
    }

    void choiceWraps()
    {
        Stage stage(R"(
            KitChoice {
                objectName: "choice"
                width: 400
                options: ["Automatic", "Hardware", "Software", "Direct3D 11", "Direct3D 12", "Vulkan", "OpenGL",
                          "A label so long that one line of a control as narrow as this has no room for it at all"]
                    .map(name => ({ label: name, value: name }))
                value: "Vulkan"
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* choice = stage.item("choice");
        const QRectF inside = Stage::rect(choice);
        QCOMPARE(inside.width(), 400.0);
        QList<QRectF> places;
        const QVariantList options = choice->property("options").value<QJSValue>().toVariant().toList();
        QCOMPARE(options.size(), 8);
        for (const QVariant& option : options) {
            QQuickItem* item = stage.control(option.toMap().value("label").toString(), choice);
            QVERIFY(item);
            const QRectF place = Stage::rect(item);
            QVERIFY(inside.contains(place));
            for (const QRectF& other : std::as_const(places)) {
                QVERIFY(!other.intersects(place));
            }
            places += place;
        }
        // The long label takes several lines instead of being cut
        QVERIFY(places.last().height() > places.first().height() * 1.4);
        verifyNothingCut(choice);
    }

    void sliderKeys()
    {
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                Row {
                    KitButton { text: "Before" }
                    KitSlider {
                        id: slider
                        objectName: "slider"
                        property real stored: 500
                        from: 500; to: 1500; step: 500; value: stored
                        onMoved: (value) => { host.log += value + ";"; stored = value }
                    }
                    KitButton { text: "After" }
                }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* slider = stage.item("slider");
        stage.focus(slider);
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.takeLog(), QString());
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.takeLog(), QString("1000;"));
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.takeLog(), QString("1500;"));
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.takeLog(), QString());
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.takeLog(), QString("1000;"));
        QCOMPARE(stage.focused(), slider);
        // Less than a step from the end: to the end
        slider->setProperty("stored", 1300);
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.takeLog(), QString("1500;"));
    }

    void sliderByMouse()
    {
        Stage stage(R"(
            KitSlider {
                objectName: "slider"
                property real stored: 0
                x: 100; y: 100; from: 0; to: 100; step: 10; value: stored
                onMoved: (value) => { host.log += value + ";"; stored = value }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const QRectF place = Stage::rect(stage.item("slider"));
        const auto at = [&](qreal part) { return QPointF(place.x() + place.width() * part, place.center().y()).toPoint(); };
        QTest::mousePress(stage.window, Qt::LeftButton, Qt::NoModifier, at(0.5));
        QCOMPARE(stage.takeLog(), QString("50;"));
        QTest::mouseMove(stage.window, at(0.5) + QPoint(1, 0));
        QCOMPARE(stage.takeLog(), QString());
        QTest::mouseMove(stage.window, at(0.7));
        QCOMPARE(stage.takeLog(), QString("70;"));
        QTest::mouseMove(stage.window, at(2));
        QCOMPARE(stage.takeLog(), QString("100;"));
        QTest::mouseRelease(stage.window, Qt::LeftButton, Qt::NoModifier, at(2));
        QCOMPARE(stage.takeLog(), QString());
        QCOMPARE(stage.focusedName(), QString("slider"));
        QVERIFY(!stage.hasRing(stage.focused()));
    }

    // From before the first new value until after the last
    void sliderIsDragged()
    {
        Stage stage(R"(
            KitSlider {
                id: slider
                objectName: "slider"
                property real stored: 0
                x: 100; y: 100; from: 0; to: 100; step: 10; value: stored
                onMoved: (value) => { host.log += value + (dragged ? " dragged;" : ";"); stored = value }
                onDraggedChanged: host.log += dragged ? "start;" : "end;"
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* slider = stage.item("slider");
        const QRectF place = Stage::rect(slider);
        const auto at = [&](qreal part) { return QPointF(place.x() + place.width() * part, place.center().y()).toPoint(); };
        QTest::mousePress(stage.window, Qt::LeftButton, Qt::NoModifier, at(0.5));
        QTest::mouseMove(stage.window, at(0.7));
        QCOMPARE(stage.takeLog(), QString("start;50 dragged;70 dragged;"));
        QTest::mouseRelease(stage.window, Qt::LeftButton, Qt::NoModifier, at(0.7));
        QCOMPARE(stage.takeLog(), QString("end;"));
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.takeLog(), QString("80;"));
        // Disabled under the mouse: no release comes
        QTest::mousePress(stage.window, Qt::LeftButton, Qt::NoModifier, at(0.5));
        slider->setEnabled(false);
        QCOMPARE(slider->property("dragged").toBool(), false);
        QTest::mouseRelease(stage.window, Qt::LeftButton, Qt::NoModifier, at(0.5));
    }

    // The owner ignores it: each new place is still told only once
    void sliderTellsOnce()
    {
        Stage stage(R"(
            KitSlider { objectName: "slider"; from: 0; to: 100; step: 10; value: 0; onMoved: (value) => host.log += value + ";" })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const QRectF place = Stage::rect(stage.item("slider"));
        const auto at = [&](qreal part) { return QPointF(place.x() + place.width() * part, place.center().y()).toPoint(); };
        QTest::mousePress(stage.window, Qt::LeftButton, Qt::NoModifier, at(0.5));
        QTest::mouseMove(stage.window, at(0.5) + QPoint(1, 0));
        QTest::mouseMove(stage.window, at(0.5) + QPoint(2, 0));
        QTest::mouseMove(stage.window, at(0.7));
        QTest::mouseMove(stage.window, at(0.5));
        QTest::mouseRelease(stage.window, Qt::LeftButton, Qt::NoModifier, at(0.5));
        QTest::mousePress(stage.window, Qt::LeftButton, Qt::NoModifier, at(0.5));
        QTest::mouseRelease(stage.window, Qt::LeftButton, Qt::NoModifier, at(0.5));
        QCOMPARE(stage.takeLog(), QString("50;70;50;50;"));
    }

    void sliderKeepsToItsSteps()
    {
        Stage stage(R"(
            KitSlider {
                objectName: "slider"
                property real stored: 0
                from: 0; to: 1; step: 0.1; value: stored
                onMoved: (value) => { stored = value; host.log += value + ";" }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* slider = stage.item("slider");
        stage.focus(slider);
        for (int i = 0; i < 11; i++) {
            stage.key(Qt::Key_Right);
        }
        QCOMPARE(stage.takeLog(), QString("0.1;0.2;0.3;0.4;0.5;0.6;0.7;0.8;0.9;1;"));
        for (int i = 0; i < 11; i++) {
            stage.key(Qt::Key_Left);
        }
        QCOMPARE(stage.takeLog(), QString("0.9;0.8;0.7;0.6;0.5;0.4;0.3;0.2;0.1;0;"));
        // From between two steps, to the next one
        slider->setProperty("stored", 0.25);
        stage.key(Qt::Key_Right);
        slider->setProperty("stored", 0.25);
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.takeLog(), QString("0.3;0.2;"));
        const QRectF place = Stage::rect(slider);
        QTest::mouseClick(stage.window, Qt::LeftButton, Qt::NoModifier, QPointF(place.x() + place.width() * 0.31, place.center().y()).toPoint());
        QCOMPARE(stage.takeLog(), QString("0.3;"));
    }

    // For screens: gives the focus back as it was, with the ring or without
    void takeFocusKeepsTheReason()
    {
        Stage stage(R"(
            Column {
                KitButton { objectName: "button"; text: "Button"; onActiveFocusChanged: host.log += focusReason + ";" }
                KitSlider { objectName: "slider"; from: 0; to: 10; step: 1; value: 5 }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* button = stage.item("button");
        for (Qt::FocusReason reason : {Qt::TabFocusReason, Qt::MouseFocusReason, Qt::OtherFocusReason, Qt::TabFocusReason}) {
            stage.focus(stage.item("slider"));
            stage.takeLog();
            QVERIFY(QMetaObject::invokeMethod(button, "takeFocus", Q_ARG(QVariant, int(reason))));
            QCOMPARE(stage.focused(), button);
            QCOMPARE(button->property("focusReason").toInt(), int(reason));
            QCOMPARE(stage.hasRing(button), reason == Qt::TabFocusReason);
            // Right already while the focus moves
            QCOMPARE(stage.takeLog(), QString("%1;").arg(int(reason)));
        }
    }

    // Holding a key down isn't pressing it again
    void keysPressOnce()
    {
        Stage stage(R"(
            Column {
                KitButton { objectName: "button"; text: "Button"; onClicked: host.log += "x" }
                KitSwitch { objectName: "switch"; onToggled: host.log += "x" }
                KitNavItem { objectName: "nav"; text: "Nav"; onClicked: host.log += "x" }
                KitChoice { options: [{ label: "Option", value: 1 }]; onChosen: host.log += "x" }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        for (QQuickItem* item : {stage.item("button"), stage.item("switch"), stage.item("nav"), stage.control("Option")}) {
            stage.focus(item);
            QVERIFY(stage.hasRing(item));
            for (Qt::Key key : {Qt::Key_Space, Qt::Key_Return, Qt::Key_Enter}) {
                QTest::keyPress(stage.window, key);
                stage.repeatKey(key);
                stage.repeatKey(key);
                QTest::keyRelease(stage.window, key);
                QCOMPARE(stage.takeLog(), QString("x"));
            }
            stage.click(item);
            QCOMPARE(stage.takeLog(), QString("x"));
            QCOMPARE(stage.focused(), item);
        }
    }

    // Two rows of three, a wrapped line, and a lone switch at the right
    void arrowsGoByPlace()
    {
        Stage stage(R"(
            KitFocusArea {
                objectName: "area"
                anchors.fill: parent
                KitCard {
                    KitRow {
                        title: "One"
                        KitChoice { options: ["1a", "1b", "1c"].map(name => ({ label: name, value: name })) }
                    }
                    KitRow {
                        title: "Two"
                        KitSlider { objectName: "slider" }
                        KitButton { text: "2b" }
                    }
                    KitRow {
                        title: "Three"
                        KitSwitch { objectName: "switch" }
                    }
                }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        // With nothing focused, any arrow goes to the first control
        stage.focus(stage.item("area"));
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedText(), QString("1a"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.focusedText(), QString("1a"));
        stage.key(Qt::Key_Right);
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.focusedText(), QString("1c"));
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedText(), QString("2b"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.focusedName(), QString("slider"));
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedName(), QString("switch"));
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedName(), QString("switch"));
        QVERIFY(stage.hasRing(stage.focused()));
        stage.key(Qt::Key_Up);
        QCOMPARE(stage.focusedText(), QString("2b"));
    }

    void arrowsSkipHiddenAndDisabled()
    {
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                Column {
                    KitButton { objectName: "first"; text: "First" }
                    KitButton { text: "Hidden"; visible: false }
                    Item { enabled: false; width: 100; height: 40; KitButton { text: "Disabled" } }
                    Row {
                        KitButton { text: "Left" }
                        KitButton { text: "Disabled"; enabled: false }
                        KitButton { text: "Hidden"; visible: false }
                        KitButton { text: "Right" }
                    }
                }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.item("first"));
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedText(), QString("Left"));
        stage.key(Qt::Key_Right);
        QCOMPARE(stage.focusedText(), QString("Right"));
        stage.key(Qt::Key_Up);
        QCOMPARE(stage.focusedText(), QString("First"));
        for (const char* next : {"Left", "Right"}) {
            stage.key(Qt::Key_Tab);
            QCOMPARE(stage.focusedText(), QString(next));
        }
        stage.key(Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(stage.focusedText(), QString("Left"));
    }

    // A button that hides itself when pressed, or options that change: carry on from there
    void arrowsGoOnFromALostControl()
    {
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                Column {
                    KitButton { text: "First" }
                    KitButton { text: "Second" }
                    KitButton { objectName: "third"; text: "Third"; onClicked: visible = false }
                    KitButton { text: "Fourth" }
                    KitChoice {
                        id: choice
                        property var names: ["a", "b"]
                        options: names.map(name => ({ label: name, value: name }))
                        onChosen: names = names.length === 2 ? ["a", "b2"] : ["a", "b", "c"]
                    }
                }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.item("third"));
        stage.key(Qt::Key_Return);
        stage.settle();
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedText(), QString("Fourth"));

        // The same number of options: the focus stays on the option
        stage.focus(stage.control("b"));
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(stage.focusedText(), QString("b2"));
        QVERIFY(stage.hasRing(stage.focused()));
    }

    // What Settings uses for "Left goes back to the sidebar"
    void unusedKeysReachTheScreen()
    {
        Stage stage(R"(
            Item {
                anchors.fill: parent
                Keys.onPressed: (event) => host.log += event.key === Qt.Key_Left ? "left;" : event.key === Qt.Key_Escape ? "escape;"
                                                     : event.key === Qt.Key_Up ? "up;" : event.key === Qt.Key_Down ? "down;" : ""
                KitFocusArea {
                    anchors.fill: parent
                    Row {
                        id: row
                        KitButton { objectName: "a"; text: "A" }
                        KitButton { objectName: "button"; text: "B" }
                    }
                    KitSlider { objectName: "slider"; anchors.top: row.bottom }
                    KitSwitch { objectName: "switch"; y: 100 }
                    KitSelect { objectName: "select"; y: 150; options: [{ label: "One", value: 1 }]; value: 1 }
                    KitField { objectName: "field"; y: 200 }
                    KitChoice { y: 250; options: [{ label: "Option", value: 1 }] }
                    KitNavItem { objectName: "nav"; y: 300; text: "Nav" }
                }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.item("button"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.focusedText(), QString("A"));
        QCOMPARE(stage.takeLog(), QString());
        stage.key(Qt::Key_Left);
        stage.key(Qt::Key_Up);
        QCOMPARE(stage.takeLog(), QString("left;up;"));
        QCOMPARE(stage.focusedText(), QString("A"));

        stage.focus(stage.item("slider"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.takeLog(), QString());

        for (QQuickItem* item : {stage.item("a"), stage.item("slider"), stage.item("switch"), stage.item("select"),
                                 stage.item("field"), stage.control("Option"), stage.item("nav")}) {
            stage.focus(item);
            stage.key(Qt::Key_Escape);
            QCOMPARE(stage.takeLog(), QString("escape;"));
            QCOMPARE(stage.focused(), item);
        }
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.takeLog(), QString("down;"));

        // Out of a field; on the Mac arrows carry the keypad modifier
        stage.focus(stage.item("field"));
        stage.type("a b");
        QCOMPARE(stage.focusedText(), QString("a b"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.focusedName(), QString("field"));
        stage.key(Qt::Key_Up, Qt::KeypadModifier);
        QCOMPARE(stage.focusedName(), QString("select"));
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedName(), QString("field"));
        stage.key(Qt::Key_Tab);
        QCOMPARE(stage.focusedText(), QString("Option"));
        QCOMPARE(stage.takeLog(), QString());
    }

    void leftGoesToTheSidebarFromTheFirstOnly()
    {
        Stage stage(QUrl::fromLocalFile(QFINDTESTDATA("Gallery.qml")));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.control("720p"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.focusedText(), QString("Native"));
        stage.key(Qt::Key_Left);
        QCOMPARE(stage.focusedName(), QString("nav0"));
    }

    void pressDoesntMoveThePage_data()
    {
        QTest::addColumn<QByteArray>("control");
        QTest::addColumn<QString>("said");
        QTest::addColumn<bool>("atTop");
        const struct {
            const char* name;
            const char* control;
            const char* said;
        } controls[] = {
            {"button", "KitButton { text: \"Button\"; onClicked: host.log += \"clicked;\" }", "clicked;"},
            {"nav item", "KitNavItem { width: 200; text: \"Nav\"; onClicked: host.log += \"clicked;\" }", "clicked;"},
            {"option", "KitChoice { options: [{ label: \"Option\", value: 1 }]; onChosen: host.log += \"chosen;\" }", "chosen;"},
            {"switch", "KitSwitch { onToggled: host.log += \"toggled;\" }", "toggled;"},
            {"slider", "KitSlider { onMoved: host.log += \"moved;\" }", "moved;"},
            {"select", "KitSelect { options: [{ label: \"One\", value: 1 }]; value: 1; onClicked: host.log += \"clicked;\" }", "clicked;"},
            {"field", "KitField { }", ""},
        };
        for (const auto& row : controls) {
            for (bool atTop : {false, true}) {
                QTest::addRow("%s at the %s", row.name, atTop ? "top" : "bottom") << QByteArray(row.control) << QString(row.said) << atTop;
            }
        }
    }

    // A press on a control that shows only in part: the page would move away under the pointer
    void pressDoesntMoveThePage()
    {
        QFETCH(QByteArray, control);
        QFETCH(QString, said);
        QFETCH(bool, atTop);
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent; flickable: page
                Flickable {
                    id: page; objectName: "page"; anchors.fill: parent; contentHeight: 2000
                    KitButton { objectName: "first"; y: 560; text: "First" }
                    Item { objectName: "place"; y: 600; width: childrenRect.width; height: childrenRect.height; )" + control + R"( }
                }
            })", {400, 300});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        // The keyboard was in use before
        stage.focus(stage.item("first"));
        QQuickItem* page = stage.item("page");
        QQuickItem* place = stage.item("place");
        const qreal before = qRound(600 + place->height() / 2 - (atTop ? 0 : 300));
        page->setProperty("contentY", before);
        stage.settle();

        const QPoint pointer(qRound(Stage::rect(place).left() + 20), atTop ? 4 : 296);
        QTest::mousePress(stage.window, Qt::LeftButton, Qt::NoModifier, pointer);
        QCOMPARE(page->property("contentY").toReal(), before);
        QTest::mouseMove(stage.window, pointer + QPoint(0, atTop ? -1 : 1));
        QTest::mouseRelease(stage.window, Qt::LeftButton, Qt::NoModifier, pointer + QPoint(0, atTop ? -1 : 1));
        QCOMPARE(page->property("contentY").toReal(), before);
        QCOMPARE(stage.takeLog(), said);
        QVERIFY(stage.focusedName() != "first");
        QVERIFY(control.startsWith("KitField") || control.startsWith("KitSelect") || !stage.hasRing(stage.focused()));
    }

    // Also when the focus comes back to the control it left, by arrow code or by Tab
    void returningReveals()
    {
        Stage stage(R"(
            KitFocusArea { objectName: "sidebar"; width: 100; height: 300; KitButton { objectName: "side"; text: "Side" } }
            KitFocusArea {
                objectName: "area"; x: 100; width: 300; height: 300; flickable: page
                Flickable {
                    id: page; objectName: "page"; anchors.fill: parent; contentHeight: 2000
                    KitButton { objectName: "control"; text: "Control"; onClicked: dialog.open() }
                }
            }
            KitDialog { id: dialog; objectName: "dialog"; acceptText: "Accept" })", {400, 300});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* page = stage.item("page");
        const auto y = [page] { return page->property("contentY").toReal(); };
        for (bool byTab : {false, true}) {
            stage.focus(stage.item("control"));
            stage.focus(stage.item("side"));
            page->setProperty("contentY", 800);
            if (byTab) {
                stage.key(Qt::Key_Tab);
            } else {
                QMetaObject::invokeMethod(stage.item("area"), "focusFirst");
            }
            QCOMPARE(stage.focusedName(), QString("control"));
            QCOMPARE(y(), 0.0);
        }
        // Already focused, but scrolled away
        page->setProperty("contentY", 800);
        QMetaObject::invokeMethod(stage.item("area"), "focusFirst");
        QCOMPARE(y(), 0.0);

        // A dialog that closes, or the window that becomes active again, leaves the page where it was
        page->setProperty("contentY", 800);
        stage.open("dialog");
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.focusedName(), QString("control"));
        QCOMPARE(y(), 800.0);
        for (QEvent::Type type : {QEvent::FocusOut, QEvent::FocusIn}) {
            QFocusEvent event(type, Qt::ActiveWindowFocusReason);
            QCoreApplication::sendEvent(stage.window, &event);
        }
        QCOMPARE(stage.focusedName(), QString("control"));
        QCOMPARE(y(), 800.0);
    }

    void contentChangesDontMoveThePage()
    {
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent; flickable: page
                Flickable {
                    id: page; objectName: "page"; anchors.fill: parent; contentHeight: column.height
                    Column {
                        id: column
                        Item { objectName: "above"; width: 10; height: 200 }
                        KitButton { objectName: "control"; text: "Control" }
                        Item { objectName: "below"; width: 10; height: 2000 }
                    }
                }
            })", {400, 300});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* page = stage.item("page");
        stage.focus(stage.item("control"));
        // Scrolled away by the wheel: stays there
        page->setProperty("contentY", 800);
        stage.item("below")->setHeight(2100);
        stage.settle();
        QCOMPARE(page->property("contentY").toReal(), 800.0);
        // Still in view, though the page could show it from its top: stays there too
        page->setProperty("contentY", 100);
        stage.item("below")->setHeight(2000);
        stage.settle();
        QCOMPARE(page->property("contentY").toReal(), 100.0);
        // Its ring would be cut: comes along
        page->setProperty("contentY", 198);
        stage.item("below")->setHeight(2100);
        stage.settle();
        QCOMPARE(page->property("contentY").toReal(), 0.0);
        // In view, and pushed out by what grows above it: comes along
        page->setProperty("contentY", 100);
        stage.item("above")->setHeight(600);
        stage.settle();
        QVERIFY(Stage::rect(page).contains(Stage::rect(stage.item("control"))));
        // At the end of a page that gets shorter
        stage.item("below")->setHeight(20);
        stage.settle();
        page->setProperty("contentY", page->property("contentHeight").toReal() - page->height());
        stage.item("above")->setHeight(300);
        stage.settle();
        QVERIFY(Stage::rect(page).contains(Stage::rect(stage.item("control"))));
    }

    void focusIsRevealed()
    {
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                flickable: page
                Flickable {
                    id: page
                    objectName: "page"
                    anchors.fill: parent
                    contentHeight: column.height + 40
                    Column {
                        id: column
                        y: 20
                        width: 300
                        spacing: 30
                        KitHeading { text: "Heading" }
                        Repeater {
                            model: 12
                            KitRow { objectName: "row" + index; title: "Row " + index; KitChoice { options: [{ label: "A long option", value: 1 }, { label: "Another long one", value: 2 }] } }
                        }
                        KitText { width: 300; text: "The last words. ".repeat(100) }
                    }
                }
            })", {300, 260});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* page = stage.item("page");
        const QRectF viewport = Stage::rect(page);
        stage.focus(stage.item("row0"));
        for (int i = 0; i < 40; i++) {
            stage.key(i < 20 ? Qt::Key_Down : Qt::Key_Up);
            stage.settle();
            if (i == 5) {
                QVERIFY(page->property("contentY").toReal() > 0);
            }
            if (i < 11 || i > 30) {
                QVERIFY(stage.focused()->property("chosen").isValid());
                QVERIFY(viewport.contains(Stage::rect(stage.focused())));
                // The words that say what the control is for come with it
                QVERIFY(viewport.contains(Stage::rect(stage.focused()->parentItem()->parentItem()->parentItem()->parentItem())));
            }
            if (i == 19) {
                // Text after the last control can be read too
                QCOMPARE(page->property("atYEnd").toBool(), true);
            }
        }
        QCOMPARE(page->property("contentY").toReal(), 0.0);

        // A smaller window keeps it in sight
        for (int i = 0; i < 6; i++) {
            stage.key(Qt::Key_Down);
        }
        stage.host->setProperty("height", 160);
        QCOMPARE(page->height(), 160.0);
        stage.settle();
        QVERIFY(Stage::rect(page).contains(Stage::rect(stage.focused())));
    }

    void dialogReturnsFocus_data()
    {
        QTest::addColumn<int>("kind");
        QTest::newRow("QQuickView") << int(Stage::View);
        QTest::newRow("ApplicationWindow") << int(Stage::AppWindow);
    }

    void dialogReturnsFocus()
    {
        QFETCH(int, kind);
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                Keys.onEscapePressed: host.log += "screen escape;"
                KitButton { text: "Other" }
                KitButton { objectName: "opener"; text: "Opener"; y: 100; onClicked: dialog.open() }
            }
            KitDialog {
                id: dialog
                objectName: "dialog"
                title: "Title"; message: "Message"; acceptText: "Accept"; rejectText: "Reject"
                onAccepted: host.log += "accepted;"
                onRejected: host.log += "rejected;"
            })",
              {800, 600}, Stage::Kind(kind));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* opener = stage.item("opener");
        stage.focus(opener);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.focusedText(), QString("Accept"));
        QVERIFY(stage.hasRing(stage.focused()));
        stage.settle();

        const QRectF window(0, 0, 800, 600);
        QVERIFY(window.contains(Stage::rect(stage.control("Accept"))));
        // As high as what is in it
        QQuickItem* scroller = stage.find([](QQuickItem* item) { return item->inherits("QQuickFlickable"); });
        QVERIFY(scroller->height() >= scroller->property("contentHeight").toReal());
        QVERIFY(!stage.find([](QQuickItem* item) { return item->isVisible() && item->inherits("QQuickScrollBar"); }));

        // Nothing leads out of it
        for (Qt::Key key : {Qt::Key_Up, Qt::Key_Down, Qt::Key_Right, Qt::Key_Tab, Qt::Key_Tab, Qt::Key_Tab, Qt::Key_Left, Qt::Key_Left}) {
            stage.key(key);
            QVERIFY(stage.focusedText() == "Accept" || stage.focusedText() == "Reject");
        }
        QCOMPARE(stage.focusedText(), QString("Reject"));

        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString("rejected;"));
        QCOMPARE(stage.object("dialog")->property("visible").toBool(), false);
        QCOMPARE(stage.focused(), opener);
        QVERIFY(stage.hasRing(opener));

        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("accepted;"));
        QCOMPARE(stage.focused(), opener);

        // Opened by mouse: the opener gets the focus back, without a ring
        stage.focus(stage.control("Other"));
        stage.click(opener);
        stage.settle();
        stage.click(stage.control("Reject"));
        QCOMPARE(stage.takeLog(), QString("rejected;"));
        QCOMPARE(stage.focused(), opener);
        QVERIFY(!stage.hasRing(opener));

        // A press outside doesn't throw away what was typed
        stage.click(opener);
        stage.settle();
        QTest::mouseClick(stage.window, Qt::LeftButton, Qt::NoModifier, QPoint(5, 5));
        QCOMPARE(stage.object("dialog")->property("visible").toBool(), true);
        QCOMPARE(stage.takeLog(), QString());
    }

    void dialogWhoseOpenerIsDeleted_data()
    {
        QTest::addColumn<bool>("early");
        QTest::newRow("while it was open") << true;
        QTest::newRow("when accepted") << false;
    }

    void dialogWhoseOpenerIsDeleted()
    {
        QFETCH(bool, early);
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                KitButton { text: "First" }
                Column {
                    y: 200
                    Repeater {
                        id: list
                        model: ["a", "b"]
                        KitButton { text: modelData; onClicked: dialog.open() }
                    }
                }
            }
            KitDialog { id: dialog; objectName: "dialog"; title: "Delete?"; acceptText: "Delete"; property bool early
                        onAboutToHide: if (early) list.model = ["b"]
                        onAccepted: list.model = ["b"] })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.object("dialog")->setProperty("early", early);
        stage.focus(stage.control("a"));
        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Return);
        stage.settle();
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedText(), QString("b"));
    }

    // Deleting a PC: a question, then another dialog, and the opener is gone
    void dialogAfterDialog()
    {
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                KitButton { text: "First" }
                KitButton { text: "Near"; y: 200 }
                KitButton { id: opener; objectName: "opener"; text: "Opener"; y: 250; onClicked: one.open() }
            }
            KitDialog { id: one; title: "One"; acceptText: "Next"; onAccepted: { opener.visible = false; two.open() } }
            KitDialog { id: two; title: "Two"; acceptText: "Done" })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.item("opener"));
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.focusedText(), QString("Next"));
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.focusedText(), QString("Done"));
        stage.settle();
        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedText(), QString("Near"));
    }

    void dialogWhoseSurroundingsAreDeleted_data()
    {
        QTest::addColumn<QString>("change");
        QTest::addColumn<QString>("next");
        QTest::newRow("its card") << "remove" << "c";
        QTest::newRow("the list is reset") << "reset" << "b";
        QTest::newRow("the list is replaced") << "replace" << "b";
        QTest::newRow("all cards") << "clear" << "Below";
    }

    // The card is around the opener, as on Home. The focus ends on the control nearest to where it was.
    void dialogWhoseSurroundingsAreDeleted()
    {
        QFETCH(QString, change);
        QFETCH(QString, next);
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                KitButton { text: "First" }
                Loader {
                    id: loader; y: 200
                    sourceComponent: Column {
                        Repeater {
                            model: cards
                            Item { width: 200; height: 60; KitButton { text: name; onClicked: dialog.open() } }
                        }
                    }
                }
                KitButton { y: 420; text: "Below" }
            }
            ListModel { id: cards; ListElement { name: "a" } ListElement { name: "b" } ListElement { name: "c" } }
            KitDialog { id: dialog; objectName: "dialog"; acceptText: "Accept" }
            function change(how) {
                if (how === "remove") {
                    cards.remove(1)
                } else if (how === "clear") {
                    cards.clear()
                } else if (how === "reset") {
                    cards.clear()
                    for (const name of ["a", "b", "c"])
                        cards.append({ name: name })
                } else {
                    loader.active = false
                    loader.active = true
                }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.control("b"));
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.focusedText(), QString("Accept"));
        QMetaObject::invokeMethod(stage.host, "change", Q_ARG(QVariant, change));
        stage.settle();
        QCOMPARE(stage.focusedText(), QString("Accept"));
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.focusedText(), next);
        QVERIFY(stage.hasRing(stage.focused()));
    }

    void dialogAfterDialogWithoutOpener_data()
    {
        QTest::addColumn<bool>("deletedFirst");
        QTest::newRow("deleted, then the second one") << true;
        QTest::newRow("the second one, then deleted") << false;
    }

    void dialogAfterDialogWithoutOpener()
    {
        QFETCH(bool, deletedFirst);
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                KitButton { text: "First" }
                Column {
                    y: 200
                    Repeater {
                        id: list
                        model: ["a", "b"]
                        Item { width: 200; height: 60; KitButton { text: modelData; onClicked: one.open() } }
                    }
                }
            }
            KitDialog {
                id: one; objectName: "one"; acceptText: "Next"
                property bool deletedFirst
                onAccepted: {
                    if (deletedFirst) list.model = ["b"]
                    two.open()
                    if (!deletedFirst) list.model = ["b"]
                }
            }
            KitDialog { id: two; acceptText: "Done" })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.object("one")->setProperty("deletedFirst", deletedFirst);
        stage.focus(stage.control("a"));
        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(stage.focusedText(), QString("Done"));
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.focusedText(), QString("b"));
        QVERIFY(stage.hasRing(stage.focused()));
    }

    // Nothing in the window has the active focus then
    void dialogOpensInTheBackground_data()
    {
        QTest::addColumn<QString>("change");
        QTest::addColumn<QString>("focused");
        QTest::newRow("after another") << "one.accept()" << "Opener";
        QTest::newRow("alone") << "one.close(); two.close(); two.open()" << "Opener";
        QTest::newRow("after two others") << "one.accept(); two.close(); two.open()" << "Opener";
        QTest::newRow("opener deleted before") << "list.model = [\"Near\"]; one.accept()" << "Near";
        QTest::newRow("opener deleted between") << "one.close(); list.model = [\"Near\"]; two.open()" << "Near";
        QTest::newRow("opener deleted after") << "one.accept(); list.model = [\"Near\"]" << "Near";
        // The page has moved the focus itself: it stays there
        QTest::newRow("moved between") << "one.close(); other.takeFocus(Qt.TabFocusReason); two.open()" << "Other";
    }

    void dialogOpensInTheBackground()
    {
        QFETCH(QString, change);
        QFETCH(QString, focused);
        if (!isWithoutScreen(QFINDTESTDATA("../../app/res/fonts"))) {
            return;
        }
        for (const bool byMouse : {false, true}) {
            Stage stage(R"(
                function change() { )" + change.toUtf8() + R"( }
                KitFocusArea {
                    anchors.fill: parent
                    KitButton { id: other; text: "Other" }
                    Column {
                        y: 200
                        Repeater {
                            id: list
                            model: ["Near", "Opener"]
                            KitButton { text: modelData; onClicked: one.open() }
                        }
                    }
                }
                KitDialog { id: one; title: "One"; onAccepted: two.open() }
                KitDialog { id: two; objectName: "two"; title: "Two"; acceptText: "Done" })");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            stage.focus(stage.control("Opener"));
            if (byMouse) {
                stage.focus(stage.control("Other"));
                stage.click(stage.control("Opener"));
            } else {
                stage.key(Qt::Key_Return);
            }
            stage.settle();
            QCOMPARE(stage.focusedText(), QString("OK"));

            OtherProgram program(stage.window);
            QVERIFY(program.isActive());
            QVERIFY(!stage.focused());
            QMetaObject::invokeMethod(stage.host, "change");
            stage.settle();
            QCOMPARE(stage.object("two")->property("visible").toBool(), true);
            QVERIFY(program.goBack());
            stage.settle();
            QCOMPARE(stage.focusedText(), QString("Done"));
            stage.key(Qt::Key_Return);
            stage.settle();
            QCOMPARE(stage.focusedText(), focused);
            if (focused == "Opener") {
                QCOMPARE(stage.hasRing(stage.focused()), !byMouse);
            }
            stage.key(focused == "Other" ? Qt::Key_Down : Qt::Key_Up);
            QCOMPARE(stage.focusedText(), QString(focused == "Near" ? "Other" : "Near"));
        }
    }

    // Each window keeps its own
    void dialogInOneOfTwoWindows()
    {
        if (!isWithoutScreen(QFINDTESTDATA("../../app/res/fonts"))) {
            return;
        }
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                KitButton { text: "First" }
                KitButton { text: "Opener"; y: 100 }
            }
            KitDialog { objectName: "dialog"; title: "Title"; acceptText: "Done" }
            Window {
                objectName: "second"; width: 300; height: 300
                KitButton { objectName: "elsewhere"; text: "Elsewhere" }
                KitDialog { title: "Title" }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickWindow* second = qobject_cast<QQuickWindow*>(stage.object("second"));
        QVERIFY(second);
        stage.focus(stage.control("Opener"));
        second->show();
        second->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), static_cast<QWindow*>(second));
        QQuickItem* elsewhere = second->findChild<QQuickItem*>("elsewhere");
        QVERIFY(elsewhere);
        stage.focus(elsewhere);
        QVERIFY(second->activeFocusItem() == elsewhere);

        stage.open("dialog");
        OtherProgram program(stage.window);
        QVERIFY(program.isActive());
        QVERIFY(program.goBack());
        stage.settle();
        QCOMPARE(stage.focusedText(), QString("Done"));
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(stage.focusedText(), QString("Opener"));
    }

    void dialogLosesItsFocusedControl_data()
    {
        QTest::addColumn<QString>("start");
        QTest::addColumn<QString>("change");
        QTest::addColumn<QString>("then");
        QTest::newRow("accept button goes") << "Pair" << "accept" << "Cancel";
        QTest::newRow("accept button is disabled") << "Pair" << "disable" << "Cancel";
        QTest::newRow("field, then accept button") << "1234" << "field accept" << "Cancel";
        QTest::newRow("accept button, then field") << "1234" << "accept field" << "Cancel";
        QTest::newRow("no other button") << "Pair" << "reject accept" << "1234";
        QTest::newRow("nothing else") << "Pair" << "field reject accept" << "";
    }

    // A pairing starts and fails: the button goes, and comes back. Return, arrows and Escape always have a place.
    // It stays there: whoever is about to press Return on Cancel must not accept.
    void dialogLosesItsFocusedControl()
    {
        QFETCH(QString, start);
        QFETCH(QString, change);
        QFETCH(QString, then);
        Stage stage(R"(
            KitButton { objectName: "opener"; text: "Opener"; onClicked: dialog.open() }
            KitDialog {
                id: dialog; objectName: "dialog"; title: "Pair"; acceptText: "Pair"; rejectText: "Cancel"
                onAccepted: host.log += "accepted;"
                onRejected: host.log += "rejected;"
                KitField { objectName: "field"; text: "1234" }
            }
            function change(what, on) {
                if (what === "field") stageField.enabled = on
                else if (what === "accept") dialog.acceptText = on ? "Pair" : ""
                else if (what === "reject") dialog.rejectText = on ? "Cancel" : ""
                else dialog.acceptEnabled = on
            }
            property Item stageField)");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QObject* dialog = stage.object("dialog");
        const auto apply = [&](bool on) {
            const QStringList parts = change.split(' ');
            for (const QString& what : parts) {
                QMetaObject::invokeMethod(stage.host, "change", Q_ARG(QVariant, what), Q_ARG(QVariant, on));
            }
            stage.settle();
        };
        stage.focus(stage.item("opener"));
        stage.key(Qt::Key_Return);
        stage.settle();
        stage.host->setProperty("stageField", QVariant::fromValue(stage.item("field")));
        for (const bool inBackground : {false, true}) {
            stage.focus(stage.control(start));
            if (inBackground) {
                stage.setActive(false);
                QVERIFY(!stage.focused());
            }
            apply(false);
            if (inBackground) {
                stage.setActive(true);
            }
            QCOMPARE(stage.focusedText(), then);
            if (!then.isEmpty()) {
                QVERIFY(stage.hasRing(stage.focused()));
            }
            apply(true);
            QCOMPARE(stage.focusedText(), then);
        }
        stage.focus(stage.control(start));
        apply(false);
        QCOMPARE(stage.takeLog(), QString());
        stage.key(then == "Cancel" ? Qt::Key_Return : Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString("rejected;"));
        QCOMPARE(dialog->property("visible").toBool(), false);
        QCOMPARE(stage.focusedName(), QString("opener"));
    }

    // Another program was active for a while: everything in the dialog is as before
    void dialogInTheBackground()
    {
        Stage stage(R"(
            KitDialog {
                objectName: "dialog"; title: "Title"; acceptText: "Accept"; rejectText: "Reject"
                onRejected: host.log += "rejected;"
                KitField { objectName: "field"; text: "1234" }
                KitSelect { objectName: "select"; options: [{ label: "One", value: 1 }]; value: 1 }
                KitSwitch { objectName: "switch" }
            }
            KitText { id: any; visible: false }
            property Item now: any.Window.activeFocusItem
            onNowChanged: if (now) log += now.objectName + ";")");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto awayAndBack = [&] {
            stage.settle();
            stage.takeLog();
            stage.setActive(false);
            QVERIFY(!stage.focused());
            stage.setActive(true);
        };
        stage.open("dialog");
        stage.focus(stage.item("field"));
        stage.item("field")->setProperty("cursorPosition", 2);
        awayAndBack();
        // Straight back, without a detour
        QCOMPARE(stage.takeLog(), QString("field;"));
        QCOMPARE(stage.item("field")->property("cursorPosition").toInt(), 2);

        stage.click(stage.item("switch"));
        QVERIFY(!stage.hasRing(stage.item("switch")));
        awayAndBack();
        QCOMPARE(stage.takeLog(), QString("switch;"));
        QVERIFY(!stage.hasRing(stage.item("switch")));

        stage.focus(stage.item("select"));
        stage.key(Qt::Key_Return);
        awayAndBack();
        QVERIFY(stage.item("selectList") && stage.item("selectList")->hasActiveFocus());
        stage.takeLog();
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.focusedName(), QString("select"));
        QVERIFY(!stage.takeLog().contains("rejected"));
        QVERIFY(!stage.item("selectList"));
        QCOMPARE(stage.object("dialog")->property("visible").toBool(), true);
    }

    // A list that is open in the dialog keeps the focus
    void dialogLeavesItsListAlone()
    {
        Stage stage(R"(
            KitDialog {
                objectName: "dialog"; title: "Title"; acceptText: "Accept"; rejectText: "Reject"
                KitSelect { objectName: "select"; options: [{ label: "One", value: 1 }]; value: 1 }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.open("dialog");
        stage.focus(stage.item("select"));
        stage.key(Qt::Key_Return);
        stage.settle();
        stage.object("dialog")->setProperty("acceptText", "");
        stage.settle();
        QVERIFY(stage.item("selectList") && stage.item("selectList")->isVisible());
        QVERIFY(stage.item("selectList")->hasActiveFocus());
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.focusedName(), QString("select"));
    }

    // Half pixels make its lines and words soft
    void dialogOnWholePixels()
    {
        Stage stage(R"(
            KitDialog { objectName: "dialog"; title: "Title"; acceptText: "Accept" })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.open("dialog");
        for (int size : {600, 601}) {
            stage.host->setProperty("width", size);
            stage.host->setProperty("height", size);
            stage.settle();
            const QPointF corner = Stage::rect(stage.control("Accept")->parentItem()->parentItem()).topLeft();
            QCOMPARE(corner, QPointF(corner.toPoint()));
        }
    }

    // One button stands where the last of two does
    void dialogButtonsEndTogether_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<QByteArray>("texts");
        QTest::newRow("side by side") << 800 << QByteArray("acceptText: \"OK\"");
        QTest::newRow("stacked") << 300 << QByteArray("acceptText: \"Yes, do all of it right away\"");
    }

    void dialogButtonsEndTogether()
    {
        QFETCH(int, width);
        QFETCH(QByteArray, texts);
        Stage stage("KitDialog { objectName: \"dialog\"; title: \"Title\"; property bool two: false\n"
                    "rejectText: two ? \"No, leave it\" : \"\"\n" + texts + " }", {width, 600});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QObject* dialog = stage.object("dialog");
        for (const bool two : {false, true}) {
            dialog->setProperty("two", two);
            stage.open("dialog");
            QQuickItem* accept = stage.control(dialog->property("acceptText").toString());
            QVERIFY(accept);
            QCOMPARE(bool(stage.control("No, leave it")), two);
            // Centred, so the dialog ends as far from the right as it starts from the left
            const qreal end = (width + dialog->property("width").toReal()) / 2 - 24;
            QVERIFY2(qAbs(Stage::rect(accept).right() - end) <= 1,
                     qPrintable(QString("%1 instead of %2").arg(Stage::rect(accept).right()).arg(end)));
            QMetaObject::invokeMethod(dialog, "close");
            stage.settle();
        }
    }

    void dialogStart_data()
    {
        QTest::addColumn<QByteArray>("dialog");
        QTest::addColumn<QString>("start");
        QTest::newRow("accept") << QByteArray() << "Accept";
        QTest::newRow("only accept") << QByteArray("rejectText: \"\"") << "Accept";
        QTest::newRow("field") << QByteArray("KitText { text: \"x\" } KitRow { KitButton { text: \"y\" } KitField { text: \"Field\" } } KitField { text: \"z\" }") << "Field";
        QTest::newRow("disabled field") << QByteArray("KitField { enabled: false }") << "Accept";
        QTest::newRow("accept disabled") << QByteArray("acceptEnabled: false") << "Reject";
        QTest::newRow("danger, only accept") << QByteArray("danger: true; rejectText: \"\"") << "Accept";
        const QByteArray wanted = "initialFocus: wanted; KitField { text: \"Field\" } KitButton { id: wanted; text: \"Wanted\"";
        QTest::newRow("initialFocus") << wanted + " }" << "Wanted";
        QTest::newRow("initialFocus, danger") << "danger: true; " + wanted + " }" << "Wanted";
        QTest::newRow("initialFocus hidden") << wanted + "; visible: false }" << "Field";
        QTest::newRow("initialFocus disabled") << wanted + "; enabled: false }" << "Field";
    }

    void dialogStart()
    {
        QFETCH(QByteArray, dialog);
        QFETCH(QString, start);
        const QByteArray reject = dialog.contains("rejectText") ? "" : "rejectText: \"Reject\"\n";
        Stage stage("KitDialog { objectName: \"dialog\"; title: \"Title\"; acceptText: \"Accept\"\n" + reject + dialog + " }");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.open("dialog");
        QCOMPARE(stage.focusedText(), start);
    }

    void dialogAnswersOnlyWhenItCan()
    {
        Stage stage(R"(
            KitButton { objectName: "opener"; text: "Opener"; onClicked: dialog.open() }
            KitDialog {
                id: dialog
                objectName: "dialog"; title: "Title"; acceptText: "Accept"; acceptEnabled: false
                onAccepted: host.log += "accepted;"
                onRejected: host.log += "rejected;"
                KitField { objectName: "field"; text: "x"; onAccepted: dialog.accept() }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QObject* dialog = stage.object("dialog");
        // Closed
        QMetaObject::invokeMethod(dialog, "accept");
        QMetaObject::invokeMethod(dialog, "reject");
        QCOMPARE(stage.takeLog(), QString());

        // Return in the field, with the button disabled
        stage.open("dialog");
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString());
        QCOMPARE(dialog->property("visible").toBool(), true);
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString("rejected;"));

        // Return held on the opener
        dialog->setProperty("acceptEnabled", true);
        for (Qt::Key key : {Qt::Key_Return, Qt::Key_Enter}) {
            stage.focus(stage.item("opener"));
            QTest::keyPress(stage.window, key);
            stage.repeatKey(key);
            stage.repeatKey(key);
            QTest::keyRelease(stage.window, key);
            QCOMPARE(stage.takeLog(), QString());
            QCOMPARE(stage.focusedName(), QString("field"));
            stage.key(key);
            QCOMPARE(stage.takeLog(), QString("accepted;"));
        }
    }

    // Closing a list or a dialog with Escape held must not leave the screen too
    void heldEscapeClosesOneThing()
    {
        Stage stage(R"(
            Item {
                anchors.fill: parent
                Keys.onEscapePressed: host.log += "screen;"
                KitFocusArea {
                    anchors.fill: parent
                    KitSelect { objectName: "select"; options: [{ label: "One", value: 1 }]; value: 1 }
                    KitSwitch { objectName: "switch"; y: 100; onToggled: dialog.open() }
                }
                KitSelect { objectName: "loose"; y: 200; options: [{ label: "One", value: 1 }]; value: 1 }
            }
            KitDialog { id: dialog; objectName: "dialog"; acceptText: "Accept" })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        for (const char* name : {"select", "loose", "switch"}) {
            stage.focus(stage.item(name));
            stage.key(Qt::Key_Return);
            QVERIFY(stage.focusedName() != name);
            QTest::keyPress(stage.window, Qt::Key_Escape);
            QCOMPARE(stage.focusedName(), QString(name));
            stage.repeatKey(Qt::Key_Escape);
            stage.repeatKey(Qt::Key_Escape);
            QTest::keyRelease(stage.window, Qt::Key_Escape);
            QCOMPARE(stage.takeLog(), QString());
            stage.key(Qt::Key_Escape);
            QCOMPARE(stage.takeLog(), QString("screen;"));
        }
    }

    // Outside a KitRow, in a dialog or a card
    void wideControlsFit()
    {
        const QByteArray controls = R"(
            KitChoice { options: Array.from({ length: 9 }, (_, i) => ({ label: "A long option " + i, value: i })) }
            KitButton { text: "A button with more words on it than there is room for in one line of a dialog" }
            KitSelect { options: [{ label: "A label with more words in it than there is room for in one line of a dialog", value: 1 }]; value: 1 }
            KitSlider { implicitWidth: 900 }
            KitField { implicitWidth: 900 }
            KitMeter { implicitWidth: 900 }
        )";
        Stage stage("Item { width: 432; height: 900; clip: true; KitCard {" + controls + "} }\n"
                    "KitDialog { objectName: \"dialog\"; title: \"Title\"; acceptText: \"Accept\"\n" + controls + "}", {900, 900});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        verifyNothingCut(stage.window->contentItem());
        stage.open("dialog");
        verifyNothingCut(stage.window->contentItem());
    }

    void dangerStartsOnReject()
    {
        Stage stage(R"(
            KitDialog {
                objectName: "dialog"; danger: true
                title: "Remove?"; acceptText: "Remove"; rejectText: "Keep"
                onAccepted: host.log += "accepted;"
                onRejected: host.log += "rejected;"
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.open("dialog");
        QCOMPARE(stage.focusedText(), QString("Keep"));
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("rejected;"));
    }

    // Long texts in a low, narrow window: buttons one below the other, the rest scrolls
    void dialogFitsASmallWindow()
    {
        Stage stage(R"(
            KitDialog {
                objectName: "dialog"
                title: "A title that needs more than one line in a window as narrow as this"
                message: "A long explanation. ".repeat(40)
                acceptText: "Yes, do all of it right away"; rejectText: "No, leave everything as it is"
                KitField { objectName: "field" }
            })", {360, 400});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.open("dialog");
        const QRectF window(0, 0, 360, 400);
        const QRectF accept = Stage::rect(stage.control("Yes, do all of it right away"));
        const QRectF reject = Stage::rect(stage.control("No, leave everything as it is"));
        QVERIFY(window.contains(accept));
        QVERIFY(window.contains(reject));
        QVERIFY(!accept.intersects(reject));
        QCOMPARE(stage.focusedName(), QString("field"));
        QVERIFY(window.contains(Stage::rect(stage.focused())));
        QVERIFY(Stage::rect(stage.focused()).bottom() <= qMin(accept.top(), reject.top()));
        verifyNothingCut(stage.window->contentItem());
        // The explanation can be scrolled by keys
        for (int i = 0; i < 10; i++) {
            stage.key(Qt::Key_Up);
        }
        stage.settle();
        QQuickItem* title = stage.find([](QQuickItem* item) { return item->property("text").toString().startsWith("A title"); });
        QVERIFY(window.contains(Stage::rect(title)));
    }

    void selectList_data()
    {
        QTest::addColumn<int>("kind");
        QTest::addColumn<int>("y");
        QTest::newRow("top") << int(Stage::View) << 10;
        QTest::newRow("bottom") << int(Stage::View) << 350;
        QTest::newRow("bottom, ApplicationWindow") << int(Stage::AppWindow) << 350;
    }

    void selectList()
    {
        QFETCH(int, kind);
        QFETCH(int, y);
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                Keys.onEscapePressed: host.log += "screen escape;"
                KitSelect {
                    objectName: "select"
                    x: 330
                    property string stored: "Language 3"
                    options: Array.from({ length: 22 }, (_, i) => ({ label: "Language " + i, value: "Language " + i }))
                        .concat([{ label: "A language with quite a long name", value: 0 }])
                    value: stored
                    onChosen: (value) => { host.log += value + ";"; stored = value }
                }
            })", {480, 400}, Stage::Kind(kind));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const QRectF window(0, 0, 480, 400);
        QQuickItem* select = stage.item("select");
        select->setY(y);
        stage.focus(select);
        QCOMPARE(stage.focusedText(), QString("Language 3"));

        for (Qt::Key key : {Qt::Key_Space, Qt::Key_Return}) {
            stage.key(key);
            stage.settle();
            QQuickItem* list = stage.item("selectList");
            QVERIFY(list && list->isVisible());
            QVERIFY(window.contains(Stage::rect(list)));
            QVERIFY(!Stage::rect(list).intersects(Stage::rect(select)));
            QVERIFY(list->height() > 150);
            verifyNothingCut(list);
            stage.key(Qt::Key_Escape);
            QCOMPARE(stage.takeLog(), QString());
            QVERIFY(!list->isVisible());
            QCOMPARE(stage.focused(), select);
            QVERIFY(stage.hasRing(select));
        }

        stage.key(Qt::Key_Return);
        for (int i = 0; i < 30; i++) {
            stage.key(Qt::Key_Down);
        }
        stage.settle();
        QQuickItem* list = stage.item("selectList");
        QQuickItem* current = list->property("currentItem").value<QQuickItem*>();
        QVERIFY(Stage::rect(list).contains(Stage::rect(current)));
        for (int i = 0; i < 2; i++) {
            stage.key(Qt::Key_Up);
        }
        QTest::keyPress(stage.window, Qt::Key_Space);
        QTest::keyRelease(stage.window, Qt::Key_Space);
        QCOMPARE(stage.takeLog(), QString("Language 20;"));
        QCOMPARE(stage.focusedText(), QString("Language 20"));
        QVERIFY(!list->isVisible());

        // By mouse; a press outside only closes the list
        stage.click(select);
        stage.settle();
        list = stage.item("selectList");
        stage.click(list->property("currentItem").value<QQuickItem*>());
        QCOMPARE(stage.takeLog(), QString("Language 20;"));
        stage.click(select);
        stage.settle();
        QVERIFY(list->isVisible());
        QTest::mouseClick(stage.window, Qt::LeftButton, Qt::NoModifier, QPoint(5, 200));
        QVERIFY(!list->isVisible());
        QCOMPARE(stage.takeLog(), QString());

        // A value that isn't among the options shows nothing, and the list still opens
        select->setProperty("stored", "Klingon");
        QCOMPARE(select->property("text").toString(), QString());
        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("Language 0;"));
    }

    void selectGoneWhileOpen()
    {
        for (const char* change : {"visible", "enabled"}) {
            Stage stage(R"(
                KitFocusArea {
                    objectName: "area"; anchors.fill: parent
                    KitButton { text: "First" }
                    KitSelect { objectName: "select"; y: 200; options: [{ label: "One", value: 1 }]; value: 1 }
                    KitButton { text: "Near"; y: 250 }
                })");
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QQuickItem* select = stage.item("select");
            stage.focus(select);
            stage.key(Qt::Key_Return);
            stage.settle();
            select->setProperty(change, false);
            stage.settle();
            QVERIFY(!stage.item("selectList") || !stage.item("selectList")->isVisible());
            QVERIFY(stage.focused() != select);
            stage.key(Qt::Key_Down);
            QCOMPARE(stage.focusedText(), QString("Near"));
        }
    }

    // Escape in a list inside a dialog leaves the dialog open
    void selectInDialog()
    {
        Stage stage(R"(
            KitDialog {
                objectName: "dialog"; title: "Title"; acceptText: "Accept"
                onRejected: host.log += "rejected;"
                KitSelect { objectName: "select"; options: [{ label: "One", value: 1 }, { label: "Two", value: 2 }]; value: 2 }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.open("dialog");
        stage.key(Qt::Key_Up);
        QCOMPARE(stage.focusedText(), QString("Two"));
        stage.key(Qt::Key_Return);
        stage.settle();
        QVERIFY(stage.item("selectList")->isVisible());
        QTest::keyPress(stage.window, Qt::Key_Escape);
        stage.repeatKey(Qt::Key_Escape);
        QTest::keyRelease(stage.window, Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString());
        QCOMPARE(stage.focusedName(), QString("select"));
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString("rejected;"));
    }

    // Settings gets its lists from C++
    void optionsFromCpp()
    {
        Stage stage(R"(
            Column {
                KitChoice { objectName: "choice"; onChosen: (value) => host.log += typeof value + ";" }
                KitSelect { objectName: "select"; onChosen: (value) => host.log += typeof value + ";" }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* select = stage.item("select");
        // Nothing to show yet
        stage.focus(select);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.focused(), select);

        const QVariantList options{QVariantMap{{"label", "Sixty"}, {"value", 60}}, QVariantMap{{"label", "Custom"}, {"value", "custom"}}};
        for (const char* name : {"choice", "select"}) {
            stage.item(name)->setProperty("options", options);
            stage.item(name)->setProperty("value", 60);
        }
        stage.settle();
        QCOMPARE(stage.control("Sixty")->property("chosen").toBool(), true);
        QCOMPARE(select->property("text").toString(), QString("Sixty"));
        stage.click(stage.control("Custom"));
        stage.focus(select);
        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("string;number;"));
    }

    void rowStacks()
    {
        Stage stage(R"(
            KitCard {
                width: 500
                KitRow {
                    id: row
                    objectName: "row"
                    property bool wide: false
                    title: "Title"
                    help: "A help text that says what this is for."
                    KitChoice {
                        objectName: "choice"
                        options: row.wide ? ["Automatic", "Hardware", "Software", "Direct3D 11", "Vulkan", "OpenGL"].map(name => ({ label: name, value: name }))
                                          : [{ label: "On", value: 1 }, { label: "Off", value: 2 }]
                    }
                }
                KitRow {
                    objectName: "many"
                    title: "Many"
                    KitSlider { objectName: "slider" }
                    KitButton { objectName: "long"; text: "A button with a really long text, longer than the whole row is wide, as can happen in other languages" }
                }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* row = stage.item("row");
        QQuickItem* choice = stage.item("choice");
        QQuickItem* help = stage.find([](QQuickItem* item) { return item->property("text").toString().startsWith("A help"); });
        QVERIFY(row && choice && help);
        QVERIFY(Stage::rect(choice).left() > Stage::rect(help).right());
        QCOMPARE(Stage::rect(choice).right(), Stage::rect(row).right());

        row->setProperty("wide", true);
        stage.settle();
        QVERIFY(Stage::rect(choice).top() >= Stage::rect(help).bottom());
        QVERIFY(Stage::rect(row).contains(Stage::rect(choice)));

        QQuickItem* many = stage.item("many");
        QVERIFY(Stage::rect(many).top() >= Stage::rect(row).bottom());
        QVERIFY(Stage::rect(many).contains(Stage::rect(stage.item("slider"))));
        QVERIFY(Stage::rect(many).contains(Stage::rect(stage.item("long"))));
        QVERIFY(!Stage::rect(stage.item("slider")).intersects(Stage::rect(stage.item("long"))));
        verifyNothingCut(stage.window->contentItem());
    }

    // Texts more than twice as long, in the narrowest page
    void longTextsAreNotCut()
    {
        Stage stage(QUrl::fromLocalFile(QFINDTESTDATA("Gallery.qml")));
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.host->setProperty("more", " ed ecco parecchie parole in più");
        stage.host->setProperty("width", 700);
        stage.settle();
        verifyNothingCut(stage.window->contentItem());
        save(stage.settle(), "long");
    }

    void cardDividers()
    {
        Stage stage(R"(
            KitCard {
                KitRow { title: "One"; visible: false }
                KitRow { title: "Two"; objectName: "two" }
                KitRow { title: "Three"; visible: false }
                Repeater { model: 1; KitRow { title: "Four"; objectName: "four" } }
                KitRow { title: "Five"; objectName: "five" }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto dividers = [&] {
            QList<qreal> places;
            stage.find([&](QQuickItem* item) {
                if (item->objectName() == "divider" && item->isVisible()) {
                    places += Stage::rect(item).y();
                }
                return false;
            });
            std::sort(places.begin(), places.end());
            return places;
        };
        const auto top = [&](const char* name) { return Stage::rect(stage.item(name)).y(); };
        QCOMPARE(dividers(), (QList<qreal>{top("four"), top("five")}));
        stage.item("two")->setVisible(false);
        stage.settle();
        QCOMPARE(dividers(), QList<qreal>{top("five")});
    }

    void screenReader_data()
    {
        QTest::addColumn<bool>("early");
        QTest::newRow("already on") << true;
        QTest::newRow("started later") << false;
    }

    // What Qt tells a screen reader once one runs. Qt 5 then writes its own values over ours.
    void screenReader()
    {
        QFETCH(bool, early);
        QAccessible::setActive(early);
        Stage stage(R"(
            Column {
                KitRow {
                    title: "Title"; help: "Help"
                    KitSwitch { objectName: "switch" }
                    KitSlider { objectName: "slider"; from: 10; to: 50; step: 5; value: 20 }
                    KitSelect { objectName: "select"; options: [{ label: "One", value: 1 }, { label: "Two", value: 2 }]; value: 1 }
                    KitChoice { objectName: "choice"; options: [{ label: "A", value: 1 }, { label: "B", value: 2 }]; value: 1 }
                    KitField { objectName: "field"; text: "typed" }
                    KitMeter { objectName: "meter" }
                    KitButton { objectName: "button"; text: "Button" }
                }
                KitNavItem { objectName: "nav"; text: "Nav"; current: true }
            }
            KitDialog { objectName: "dialog"; title: "Remove?"; acceptText: "Accept" })");
        QAccessible::setActive(true);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto face = [](QQuickItem* item) { return QAccessible::queryAccessibleInterface(item); };
        const auto check = [&](QQuickItem* item, QAccessible::Role role, const char* name, const char* description) {
            QVERIFY(item && face(item));
            QCOMPARE(face(item)->role(), role);
            QCOMPARE(face(item)->text(QAccessible::Name), QString(name));
            QCOMPARE(face(item)->text(QAccessible::Description), QString(description));
        };
        const auto checked = [&](QQuickItem* item) { return face(item)->state().checkable && face(item)->state().checked; };

        // Twice: before and after everything changes
        for (int i = 0; i < 2; i++) {
            check(stage.item("switch"), QAccessible::CheckBox, "Title", "Help");
            check(stage.item("slider"), QAccessible::Slider, "Title", "Help");
            check(stage.item("select"), QAccessible::ComboBox, "Title", i ? "Two. Help" : "One. Help");
            check(stage.item("choice"), QAccessible::Grouping, "Title", "Help");
            check(stage.control("A"), QAccessible::RadioButton, "A", "");
            check(stage.item("field"), QAccessible::EditableText, "Title", "Help");
            check(stage.item("meter"), QAccessible::ProgressBar, "Title", "Help");
            check(stage.item("button"), QAccessible::Button, "Button", "Help");
            check(stage.item("nav"), QAccessible::PageTab, "Nav", "");
            QCOMPARE(face(stage.item("field"))->text(QAccessible::Value), QString("typed"));

            QCOMPARE(bool(face(stage.item("switch"))->state().checkable), true);
            QCOMPARE(checked(stage.item("switch")), i == 1);
            QCOMPARE(bool(face(stage.control("A"))->state().checkable), true);
            QCOMPARE(checked(stage.control("A")), i == 0);
            QCOMPARE(checked(stage.control("B")), i == 1);
            QCOMPARE(bool(face(stage.item("nav"))->state().selected), i == 0);

            QAccessibleValueInterface* value = face(stage.item("slider"))->valueInterface();
            QVERIFY(value);
            QCOMPARE(value->currentValue().toReal(), i ? 30.0 : 20.0);
            QCOMPARE(value->minimumValue().toReal(), 10.0);
            QCOMPARE(value->maximumValue().toReal(), 50.0);
            QCOMPARE(value->minimumStepSize().toReal(), 5.0);

            stage.item("switch")->setProperty("checked", true);
            stage.item("slider")->setProperty("value", 30);
            stage.item("select")->setProperty("value", 2);
            stage.item("choice")->setProperty("value", 2);
            stage.item("nav")->setProperty("current", false);
        }

        stage.focus(stage.item("select"));
        stage.key(Qt::Key_Return);
        stage.settle();
        QQuickItem* line = stage.item("selectList")->property("currentItem").value<QQuickItem*>();
        check(line, QAccessible::ListItem, "Two", "");
        QCOMPARE(bool(face(line)->state().selected), true);
        stage.key(Qt::Key_Escape);

        stage.open("dialog");
        QQuickItem* frame = stage.focused();
        while (frame && !(face(frame) && face(frame)->role() == QAccessible::Dialog)) {
            frame = frame->parentItem();
        }
        check(frame, QAccessible::Dialog, "Remove?", "");
    }

    void screenReaderObeysDisabled()
    {
        Stage stage(R"(
            Column {
                id: all
                objectName: "all"
                KitButton { objectName: "button"; text: "Button"; onClicked: host.log += "button;" }
                KitNavItem { objectName: "nav"; text: "Nav"; onClicked: host.log += "nav;" }
                KitChoice { options: [{ label: "Option", value: 1 }]; onChosen: host.log += "option;" }
                KitSwitch { objectName: "switch"; onToggled: host.log += "switch;" }
                KitSlider { objectName: "slider"; from: 0; to: 10; step: 1; value: 5; onMoved: (value) => host.log += "slider" + value + ";" }
                KitSelect { objectName: "select"; options: [{ label: "One", value: 1 }]; value: 1; onClicked: host.log += "select;" }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QAccessible::setActive(true);
        const QList<QQuickItem*> controls = {stage.item("button"), stage.item("nav"), stage.control("Option"),
                                             stage.item("switch"), stage.item("slider"), stage.item("select")};
        const auto doAll = [&] {
            for (QQuickItem* control : controls) {
                QAccessibleActionInterface* actions = QAccessible::queryAccessibleInterface(control)->actionInterface();
                for (const QString& name : {QAccessibleActionInterface::pressAction(), QAccessibleActionInterface::toggleAction(),
                                            QAccessibleActionInterface::increaseAction(), QAccessibleActionInterface::decreaseAction()}) {
                    actions->doAction(name);
                }
            }
            stage.settle();
        };

        stage.item("all")->setEnabled(false);
        doAll();
        QCOMPARE(stage.takeLog(), QString());
        QCOMPARE(stage.item("switch")->property("checked").toBool(), false);
        QCOMPARE(stage.item("slider")->property("value").toReal(), 5.0);
        QVERIFY(!stage.item("selectList") || !stage.item("selectList")->isVisible());

        // Proves that the actions are the right ones
        stage.item("all")->setEnabled(true);
        doAll();
        QCOMPARE(stage.takeLog(), QString("button;nav;option;switch;switch;slider6;slider4;select;"));
        QVERIFY(stage.item("selectList")->isVisible());
    }

    void rowReadsAloud()
    {
        Stage stage(R"(
            Column {
                KitRow {
                    id: row
                    objectName: "row"
                    title: "Title"
                    help: "Help"
                    KitSwitch { objectName: "switch" }
                    KitSlider { objectName: "slider" }
                    KitSelect { objectName: "select" }
                    KitField { objectName: "field" }
                    KitMeter { objectName: "meter" }
                    KitChoice { objectName: "choice"; options: [{ label: "Option", value: 1 }] }
                    Item { width: 100; height: 40; KitButton { objectName: "button"; text: "Button" } }
                }
                KitField { objectName: "loose"; placeholder: "Placeholder" }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto name = [&](QQuickItem* item) { return QAccessible::queryAccessibleInterface(item)->text(QAccessible::Name); };
        const auto description = [&](QQuickItem* item) { return QAccessible::queryAccessibleInterface(item)->text(QAccessible::Description); };
        for (const char* control : {"switch", "slider", "select", "field", "meter", "choice"}) {
            QCOMPARE(name(stage.item(control)), QString("Title"));
            QVERIFY2(description(stage.item(control)) == "Help", control);
        }
        // What has words of its own keeps them
        QCOMPARE(name(stage.item("button")), QString("Button"));
        QCOMPARE(description(stage.item("button")), QString("Help"));
        QCOMPARE(name(stage.control("Option")), QString("Option"));
        QCOMPARE(name(stage.item("loose")), QString("Placeholder"));

        stage.item("row")->setProperty("title", "Titolo");
        QCOMPARE(name(stage.item("switch")), QString("Titolo"));
    }

    void field()
    {
        Stage stage(R"(
            KitField {
                objectName: "field"
                validator: IntValidator { bottom: 256; top: 8192 }
                onAccepted: host.log += "accepted;"
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* field = stage.item("field");
        stage.click(field);
        QVERIFY(stage.hasRing(field));
        stage.type("25");
        QCOMPARE(field->property("acceptable").toBool(), false);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString());
        stage.type("6x");
        QCOMPARE(field->property("text").toString(), QString("256"));
        QCOMPARE(field->property("acceptable").toBool(), true);
        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Enter);
        QCOMPARE(stage.takeLog(), QString("accepted;accepted;"));
        field->setProperty("password", true);
        QCOMPARE(field->property("displayText").toString().contains('2'), false);
    }

    void menuKeys()
    {
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                Keys.onEscapePressed: host.log += "screen escape;"
                KitButton { id: opener; objectName: "opener"; text: "Opener"; onClicked: menu.openAt(opener) }
            }
            KitMenu {
                id: menu
                entries: [{ text: "Off", value: "off", enabled: false }, { text: "First", value: 1 },
                          { text: "Between", value: "between", enabled: false }, { text: "Hidden", value: "2", checked: true },
                          { text: "Remove", value: null, danger: true }, { text: "End", value: "end", enabled: false }]
                onChosen: (value) => host.log += typeof value + " " + value + ";"
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* opener = stage.item("opener");
        stage.focus(opener);
        const auto currentText = [&] {
            return stage.item("menuList")->property("currentItem").value<QQuickItem*>()->property("text").toString();
        };
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(currentText(), QString("First"));
        // Neither end leads anywhere
        stage.key(Qt::Key_Up);
        QCOMPARE(currentText(), QString("First"));
        stage.key(Qt::Key_Down);
        QCOMPARE(currentText(), QString("Hidden"));
        stage.key(Qt::Key_Down);
        stage.key(Qt::Key_Down);
        QCOMPARE(currentText(), QString("Remove"));
        stage.key(Qt::Key_Up);
        QCOMPARE(currentText(), QString("Hidden"));
        QTest::keyPress(stage.window, Qt::Key_Return);
        stage.repeatKey(Qt::Key_Return);
        QTest::keyRelease(stage.window, Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("string 2;"));
        QCOMPARE(stage.focused(), opener);

        // Starts at the top again. Escape, also a held one, closes only the menu.
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(currentText(), QString("First"));
        QTest::keyPress(stage.window, Qt::Key_Escape);
        stage.repeatKey(Qt::Key_Escape);
        QTest::keyRelease(stage.window, Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString());
        QVERIFY(!stage.menuIsOpen());
        QCOMPARE(stage.focused(), opener);
    }

    void menuByMouse()
    {
        Stage stage(R"(
            KitButton { id: opener; objectName: "opener"; text: "Opener"; onClicked: menu.openAt(opener) }
            KitButton { objectName: "other"; text: "Other"; x: 600; onClicked: host.log += "other;" }
            KitMenu {
                id: menu; objectName: "menu"
                entries: [{ text: "One", value: 1 }, { text: "Two", value: 2, enabled: false }]
                onChosen: (value) => host.log += value + ";"
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        const auto open = [&] {
            stage.click(stage.item("opener"));
            stage.settle();
        };
        const auto line = [&](const char* text) {
            return stage.find([&](QQuickItem* item) { return item->property("entry").isValid() && item->property("text").toString() == text; });
        };
        open();
        QVERIFY(stage.menuIsOpen());
        stage.click(line("Two"));
        QCOMPARE(stage.takeLog(), QString());
        QVERIFY(stage.menuIsOpen());
        stage.click(line("One"));
        QCOMPARE(stage.takeLog(), QString("1;"));
        QVERIFY(!stage.menuIsOpen());

        // A press outside only closes it
        open();
        stage.click(stage.item("other"));
        QVERIFY(!stage.menuIsOpen());
        QCOMPARE(stage.takeLog(), QString());
        QCOMPARE(stage.focused(), stage.item("opener"));
        QVERIFY(!stage.hasRing(stage.focused()));

        // What can be chosen doesn't change under the hand
        open();
        stage.object("menu")->setProperty("entries", QVariantList{QVariantMap{{"text", "New"}, {"value", 3}}});
        stage.settle();
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("1;"));
        // Also from C++
        open();
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("3;"));

        // Nothing to show
        stage.object("menu")->setProperty("entries", QVariantList());
        open();
        QVERIFY(!stage.menuIsOpen());
    }

    void menuStaysInWindow_data()
    {
        QTest::addColumn<QPoint>("place");
        QTest::addColumn<QSize>("window");
        QTest::addColumn<int>("count");
        QTest::addColumn<bool>("atPoint");
        const QSize usual(1280, 600);
        for (const bool atPoint : {false, true}) {
            const char* how = atPoint ? "point" : "control";
            QTest::addRow("%s, bottom right", how) << QPoint(1240, 560) << usual << 9 << atPoint;
            QTest::addRow("%s, bottom left", how) << QPoint(0, 560) << usual << 9 << atPoint;
            QTest::addRow("%s, top left", how) << QPoint(0, 0) << usual << 9 << atPoint;
            QTest::addRow("%s, middle", how) << QPoint(600, 300) << usual << 9 << atPoint;
            // Its lines wrap
            QTest::addRow("%s, narrow window", how) << QPoint(100, 300) << QSize(200, 500) << 6 << atPoint;
            QTest::addRow("%s, more than fits", how) << QPoint(1240, 560) << usual << 40 << atPoint;
        }
    }

    void menuStaysInWindow()
    {
        QFETCH(QPoint, place);
        QFETCH(QSize, window);
        QFETCH(int, count);
        QFETCH(bool, atPoint);
        Stage stage(R"(
            Item {
                id: opener; objectName: "opener"; width: 40; height: 40
                function open(menu, atPoint) { if (atPoint) menu.openAtPoint(opener, 39, 39); else menu.openAt(opener) }
            }
            KitMenu {
                id: menu; objectName: "menu"
                property int count: 9
                entries: Array.from({ length: count }, (_, i) => ({ text: "Pair with a one-time password " + i, value: i, checked: i === 1 }))
            })", window);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* opener = stage.item("opener");
        opener->setPosition(place);
        stage.object("menu")->setProperty("count", count);
        QMetaObject::invokeMethod(opener, "open", Q_ARG(QVariant, QVariant::fromValue(stage.object("menu"))), Q_ARG(QVariant, atPoint));
        stage.settle();
        QQuickItem* list = stage.item("menuList");
        QVERIFY(stage.menuIsOpen());
        // The frame around the list
        const QRectF frame = Stage::rect(list->parentItem());
        QVERIFY(QRectF(QPointF(), window).contains(frame));
        QVERIFY(frame.height() > 200);
        if (atPoint) {
            QCOMPARE(frame.topLeft(), QPointF(qMin(place.x() + 39.0, window.width() - 8 - frame.width()),
                                              qMax(8.0, qMin(place.y() + 39.0, window.height() - 8 - frame.height()))));
        } else {
            QVERIFY(!frame.intersects(Stage::rect(opener)));
        }
        verifyNothingCut(list);
        // One text line each, if there is room for it
        QCOMPARE(list->property("contentHeight").toReal() == count * 38.0, window.width() > 200);
    }

    void menuClosesWithTheWindowsSize()
    {
        Stage stage(R"(
            KitButton { id: opener; objectName: "opener"; text: "Opener"; onClicked: menu.openAt(opener) }
            KitMenu { id: menu; entries: [{ text: "One", value: 1 }] })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.click(stage.item("opener"));
        stage.settle();
        QVERIFY(stage.menuIsOpen());
        stage.host->setProperty("width", 700);
        stage.settle();
        QVERIFY(!stage.menuIsOpen());
        QCOMPARE(stage.focused(), stage.item("opener"));
    }

    void menuReturnsFocus()
    {
        Stage stage(R"(
            KitFocusArea {
                anchors.fill: parent
                KitButton { id: first; text: "First" }
                Column {
                    y: 200
                    Repeater {
                        id: list
                        model: ["a", "b"]
                        // As a card: what has the focus isn't what is deleted, but in it
                        Item {
                            width: 200; height: 60
                            KitButton { id: button; objectName: modelData; text: modelData; onClicked: menu.openAt(button) }
                        }
                    }
                }
            }
            KitMenu {
                id: menu; objectName: "menu"; entries: [{ text: "One", value: 1 }]
                onChosen: { host.log += first.windowFocus.objectName + ";"; if (next) dialog.open() }
                property bool next: false
            }
            KitDialog { id: dialog; acceptText: "Accept" }
            function shorten() { list.model = ["b"] })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* opener = stage.item("a");
        for (const bool byKeyboard : {true, false}) {
            for (Qt::Key key : {Qt::Key_Return, Qt::Key_Escape}) {
                if (byKeyboard) {
                    stage.focus(opener);
                    stage.key(Qt::Key_Return);
                } else {
                    stage.focus(stage.item("b"));
                    stage.click(opener);
                }
                stage.settle();
                QVERIFY(stage.focused() != opener);
                stage.key(key);
                // Before chosen()
                QCOMPARE(stage.takeLog(), QString(key == Qt::Key_Return ? "a;" : ""));
                QCOMPARE(stage.focused(), opener);
                QCOMPARE(stage.hasRing(opener), byKeyboard);
            }
        }

        // Another dialog can open from chosen(), and gives the focus back too
        stage.object("menu")->setProperty("next", true);
        stage.focus(stage.item("b"));
        stage.focus(opener);
        stage.key(Qt::Key_Return);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.focusedText(), QString("Accept"));
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.focused(), opener);
        QVERIFY(stage.hasRing(opener));
        stage.object("menu")->setProperty("next", false);

        // The opener is deleted meanwhile: the arrows go on from where it was
        stage.key(Qt::Key_Return);
        stage.settle();
        QMetaObject::invokeMethod(stage.host, "shorten");
        stage.settle();
        stage.key(Qt::Key_Escape);
        QVERIFY(stage.focused());
        stage.key(Qt::Key_Down);
        QCOMPARE(stage.focusedText(), QString("b"));
        QVERIFY(stage.hasRing(stage.focused()));
    }

    void menuRequested_data()
    {
        QTest::addColumn<QString>("way");
        QTest::addColumn<QString>("said");
        QTest::newRow("right click") << "right" << "menu 30 10 false;";
        QTest::newRow("long press") << "long" << "menu 30 10 false;";
        QTest::newRow("long touch") << "touch" << "menu 30 10 false;";
        QTest::newRow("Menu key") << "menu" << "menu 100 40 true;";
        QTest::newRow("Shift+F10") << "f10" << "menu 100 40 true;";
    }

    // Also with the menu that opens from it, which must stay open
    void menuRequested()
    {
        QFETCH(QString, way);
        QFETCH(QString, said);
        Stage stage(R"(
            Item {
                anchors.fill: parent
                Keys.onPressed: (event) => { if (event.key !== Qt.Key_Shift) host.log += "screen;" }
                KitPressable {
                    id: card; objectName: "card"; x: 50; y: 50; width: 200; height: 80; hasMenu: true; reach: 5
                    onClicked: host.log += "clicked;"
                    onMenuRequested: (x, y, byKeyboard) => {
                        host.log += "menu " + x + " " + y + " " + byKeyboard + ";"
                        menu.openAtPoint(card, x, y)
                    }
                }
            }
            KitMenu { id: menu; entries: [{ text: "One", value: 1 }] })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* card = stage.item("card");
        const QPoint point(80, 60);
        if (way == "right") {
            QTest::mousePress(stage.window, Qt::RightButton, Qt::NoModifier, point);
            QCOMPARE(card->property("down").toBool(), false);
            QTest::mouseRelease(stage.window, Qt::RightButton, Qt::NoModifier, point);
        } else if (way == "long" || way == "touch") {
            stage.press(point, way == "touch");
            QTRY_VERIFY(stage.menuIsOpen());
            stage.release(point, way == "touch");
        } else {
            stage.focus(card);
            const Qt::Key key = way == "menu" ? Qt::Key_Menu : Qt::Key_F10;
            const Qt::KeyboardModifiers modifiers = way == "menu" ? Qt::NoModifier : Qt::ShiftModifier;
            QTest::keyPress(stage.window, key, modifiers);
            QTest::keyRelease(stage.window, key, modifiers);
        }
        stage.settle();
        QCOMPARE(stage.takeLog(), said);
        QVERIFY(stage.menuIsOpen());
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.focused(), card);
        QCOMPARE(card->property("visualFocus").toBool(), way == "menu" || way == "f10");
    }

    // Held down it asks once, and still doesn't reach the screen
    void heldMenuKey()
    {
        Stage stage(R"(
            Item {
                anchors.fill: parent
                Keys.onPressed: host.log += "screen;"
                KitButton { objectName: "button"; text: "Button"; hasMenu: true; onMenuRequested: host.log += "menu;" }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.item("button"));
        QTest::keyPress(stage.window, Qt::Key_Menu);
        stage.repeatKey(Qt::Key_Menu);
        QTest::keyRelease(stage.window, Qt::Key_Menu);
        QCOMPARE(stage.takeLog(), QString("menu;"));
        // F10 alone is somebody else's
        stage.key(Qt::Key_F10);
        QCOMPARE(stage.takeLog(), QString("screen;"));
    }

    // main.qml opens Settings then
    void menuKeyPassesOn()
    {
        Stage stage(R"(
            Item {
                anchors.fill: parent
                Keys.onMenuPressed: (event) => { host.log += "screen;"; event.accepted = false }
                KitButton { objectName: "button"; text: "Button"; onMenuRequested: host.log += "menu;"; onClicked: host.log += "clicked;" }
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.focus(stage.item("button"));
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Menu, Qt::NoModifier);
        QCoreApplication::sendEvent(stage.window, &press);
        QVERIFY(!press.isAccepted());
        QCOMPARE(stage.takeLog(), QString("screen;"));
        QTest::mouseClick(stage.window, Qt::RightButton, Qt::NoModifier, Stage::rect(stage.item("button")).center().toPoint());
        QCOMPARE(stage.takeLog(), QString());
    }

    void longPressIsNotAClick_data()
    {
        QTest::addColumn<bool>("touch");
        QTest::newRow("mouse") << false;
        QTest::newRow("touch") << true;
    }

    // Without a menu, a press that takes long is still one
    void longPressIsNotAClick()
    {
        QFETCH(bool, touch);
        Stage stage(R"(
            KitButton { objectName: "button"; text: "Button"; hasMenu: true
                        onMenuRequested: host.log += "menu;"; onClicked: host.log += "clicked;" })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* button = stage.item("button");
        const QPoint middle = Stage::rect(button).center().toPoint();
        stage.press(middle, touch);
        QTRY_COMPARE(stage.host->property("log").toString(), QString("menu;"));
        stage.release(middle, touch);
        QCOMPARE(stage.takeLog(), QString("menu;"));
        stage.press(middle, touch);
        stage.release(middle, touch);
        QCOMPARE(stage.takeLog(), QString("clicked;"));

        button->setProperty("hasMenu", false);
        stage.press(middle, touch);
        QTest::qWait(QGuiApplication::styleHints()->mousePressAndHoldInterval() + 200);
        stage.release(middle, touch);
        QCOMPARE(stage.takeLog(), QString("clicked;"));
    }

    void longPressHoldsThePage_data() { longPressIsNotAClick_data(); }

    // The page doesn't scroll away under the menu, and scrolls again after it
    void longPressHoldsThePage()
    {
        QFETCH(bool, touch);
        Stage stage(R"(
            Flickable {
                objectName: "page"; anchors.fill: parent; contentHeight: 3000
                KitPressable {
                    id: card; y: 200; width: 300; height: 80; hasMenu: true
                    onClicked: host.log += "clicked;"
                    onMenuRequested: (x, y) => { host.log += "menu;"; menu.openAtPoint(card, x, y) }
                }
            }
            KitMenu { id: menu; entries: [{ text: "One", value: 1 }] })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* page = stage.item("page");
        const auto dragUp = [&] {
            for (int y = 235; y >= 130; y -= 5) {
                stage.move({100, y}, touch);
                QTest::qWait(5);
            }
        };
        stage.press({100, 240}, touch);
        QTRY_VERIFY(stage.menuIsOpen());
        dragUp();
        QCOMPARE(page->property("contentY").toReal(), 0.0);
        stage.release({100, 130}, touch);
        stage.settle();
        QCOMPARE(page->property("contentY").toReal(), 0.0);
        QCOMPARE(page->property("moving").toBool(), false);
        QCOMPARE(stage.takeLog(), QString("menu;"));
        QVERIFY(stage.menuIsOpen());

        stage.key(Qt::Key_Escape);
        stage.settle();
        stage.press({100, 240}, touch);
        dragUp();
        stage.release({100, 130}, touch);
        QVERIFY(page->property("contentY").toReal() > 0);
        QCOMPARE(stage.takeLog(), QString());
    }

    void menuOnWholePixels()
    {
        Stage stage(R"(
            KitPressable {
                id: card; objectName: "card"; x: 0.5; y: 200.5; width: 301; height: 81; hasMenu: true
                onClicked: menu.openAt(card)
                onMenuRequested: (x, y) => menu.openAtPoint(card, x, y)
            }
            KitSelect { objectName: "select"; x: 400.5; y: 30.5; width: 200.5; options: [{ label: "One", value: 1 }]; value: 1 }
            KitMenu { id: menu; entries: [{ text: "One", value: 1 }] })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* card = stage.item("card");
        // Below, and above from near the bottom
        for (qreal y : {200.5, 510.5}) {
            card->setY(y);
            for (Qt::Key key : {Qt::Key_Menu, Qt::Key_Return}) {
                stage.focus(card);
                stage.key(key);
                stage.settle();
                QVERIFY(stage.menuIsOpen());
                const QRectF frame = Stage::rect(stage.item("menuList")->parentItem());
                QCOMPARE(frame, QRectF(frame.toRect()));
                stage.key(Qt::Key_Escape);
            }
        }
        stage.focus(stage.item("select"));
        stage.key(Qt::Key_Return);
        stage.settle();
        const QRectF frame = Stage::rect(stage.item("selectList")->parentItem());
        QCOMPARE(frame, QRectF(frame.toRect()));
    }

    void busyStopsWhenHidden_data()
    {
        QTest::addColumn<QString>("change");
        for (const char* change : {"hidden", "in something hidden", "not running", "window hidden"}) {
            QTest::newRow(change) << QString(change);
        }
    }

    void busyStopsWhenHidden()
    {
        QFETCH(QString, change);
        Stage stage(R"(
            Item { objectName: "around"; width: 100; height: 100; KitBusy { objectName: "busy"; running: true } })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* busy = stage.item("busy");
        const auto dots = [&] {
            QList<qreal> seen;
            const QList<QQuickItem*> children = busy->childItems();
            for (QQuickItem* dot : children) {
                if (dot->width() > 0) {
                    seen += dot->opacity();
                }
            }
            return seen;
        };
        QCOMPARE(dots().size(), 3);
        // Proves that frames are seen
        QSignalSpy frames(stage.window, &QQuickWindow::frameSwapped);
        const QList<qreal> before = dots();
        QTRY_VERIFY(dots() != before);
        QTRY_VERIFY(frames.count() > 0);

        if (change == "hidden") {
            busy->setVisible(false);
        } else if (change == "in something hidden") {
            stage.item("around")->setVisible(false);
        } else if (change == "not running") {
            busy->setProperty("running", false);
        } else {
            stage.window->hide();
        }
        // The change itself takes a frame or two
        QTRY_VERIFY((frames.clear(), QTest::qWait(100), frames.isEmpty()));
        const QList<qreal> stopped = dots();
        for (int i = 0; i < 10; i++) {
            QTest::qWait(50);
            QCOMPARE(dots(), stopped);
        }
        QCOMPARE(frames.count(), 0);
    }

    void dialogWithoutAccept()
    {
        Stage stage(R"(
            KitButton { objectName: "opener"; text: "Opener"; onClicked: dialog.open() }
            KitDialog {
                id: dialog; objectName: "dialog"; title: "Pairing"; message: "Enter 1234 on the PC. ".repeat(6)
                acceptText: ""; rejectText: "Cancel"; busy: true
                onAccepted: host.log += "accepted;"
                onRejected: host.log += "rejected;"
            })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QObject* dialog = stage.object("dialog");
        const auto dots = [&] { return stage.find([](QQuickItem* item) { return item->isVisible() && item->property("running").toBool(); }); };
        stage.focus(stage.item("opener"));
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(stage.focusedText(), QString("Cancel"));
        QVERIFY(stage.hasRing(stage.focused()));
        QVERIFY(!stage.control(""));
        // Where the last of two buttons stands
        const qreal end = (800 + dialog->property("width").toReal()) / 2 - 24;
        QVERIFY(qAbs(Stage::rect(stage.focused()).right() - end) <= 1);
        // The dots are beside the message, not on it
        QQuickItem* message = stage.find([](QQuickItem* item) { return item->property("text").toString().startsWith("Enter 1234"); });
        QVERIFY(message && dots());
        QVERIFY(!Stage::rect(dots()).intersects(Stage::rect(message)));
        QVERIFY(Stage::rect(dots()).center().y() > Stage::rect(message).top());
        QVERIFY(Stage::rect(dots()).center().y() < Stage::rect(message).bottom());
        verifyNothingCut(stage.window->contentItem());
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString("rejected;"));

        // Not busy: the message has the whole width
        const qreal narrow = message->width();
        dialog->setProperty("busy", false);
        stage.key(Qt::Key_Return);
        stage.settle();
        QVERIFY(!dots());
        QVERIFY(message->width() > narrow);
        stage.key(Qt::Key_Return);
        QCOMPARE(stage.takeLog(), QString("rejected;"));

        // The button goes while it has the focus: Escape still answers
        dialog->setProperty("acceptText", "Pair");
        stage.key(Qt::Key_Return);
        stage.settle();
        QCOMPARE(stage.focusedText(), QString("Pair"));
        dialog->setProperty("acceptText", "");
        dialog->setProperty("busy", true);
        stage.settle();
        stage.key(Qt::Key_Escape);
        QCOMPARE(stage.takeLog(), QString("rejected;"));
        QCOMPARE(stage.focusedName(), QString("opener"));
    }

    void menuReadsAloud()
    {
        QAccessible::setActive(true);
        Stage stage(R"(
            KitButton { id: opener; objectName: "opener"; text: "Opener"; onClicked: menu.openAt(opener) }
            KitMenu { id: menu; entries: [{ text: "Hide", value: 1, checked: true }, { text: "Play", value: 2 }] })");
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.click(stage.item("opener"));
        stage.settle();
        const auto face = [](QQuickItem* item) { return QAccessible::queryAccessibleInterface(item); };
        QQuickItem* list = stage.item("menuList");
        QCOMPARE(face(list)->role(), QAccessible::PopupMenu);
        QQuickItem* line = list->property("currentItem").value<QQuickItem*>();
        QCOMPARE(face(line)->role(), QAccessible::MenuItem);
        QCOMPARE(face(line)->text(QAccessible::Name), QString("Hide"));
        QVERIFY(face(line)->state().checkable && face(line)->state().checked);
        stage.key(Qt::Key_Down);
        line = list->property("currentItem").value<QQuickItem*>();
        QCOMPARE(face(line)->text(QAccessible::Name), QString("Play"));
        QVERIFY(!face(line)->state().checkable);
    }

    // What is empty takes no room, and what is there stands in its place
    void waitingShowsWhatItHas()
    {
        Stage stage(R"(
            KitWaiting { objectName: "waiting" })", {1280, 600});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        QQuickItem* waiting = stage.item("waiting");
        QCOMPARE(Stage::rect(waiting), QRectF(0, 0, 1280, 600));
        const auto text = [&](const QString& words) {
            return stage.find([&](QQuickItem* item) {
                return item->inherits("QQuickText") && item->isVisible() && item->property("text").toString() == words;
            });
        };
        const auto set = [&](const char* name, const QVariant& value) { waiting->setProperty(name, value); stage.settle(); };
        const auto dots = [&] { return stage.find([](QQuickItem* item) { return item->isVisible() && item->property("running").toBool() && item->implicitWidth() == 36; }); };
        const auto texts = [&] {
            int count = 0;
            stage.find([&](QQuickItem* item) { count += item->inherits("QQuickText") && item->isVisible(); return false; });
            return count;
        };
        QCOMPARE(texts(), 0);
        QVERIFY(!stage.item("warning")->isVisible());
        QVERIFY(dots());

        set("title", "Starting Hades...");
        QCOMPARE(texts(), 1);
        QQuickItem* title = text("Starting Hades...");
        QVERIFY(title);
        QCOMPARE(title->property("level").toInt(), 1);
        QVERIFY(qAbs(Stage::rect(title).center().x() - 640) <= 1);
        QVERIFY(title->width() <= 640);
        QVERIFY(Stage::rect(dots()).bottom() < Stage::rect(title).top());
        QVERIFY(qAbs(Stage::rect(dots()).center().x() - 640) <= 1);
        // Alone, it and the dots are in the middle
        QVERIFY(qAbs((Stage::rect(dots()).top() + Stage::rect(title).bottom()) / 2 - 300) <= 1);

        // The title stays where it is when the dots come and go
        const QRectF place = Stage::rect(title);
        set("running", false);
        QVERIFY(!dots());
        QCOMPARE(Stage::rect(title), place);
        set("running", true);

        set("detail", "Connecting");
        QVERIFY(Stage::rect(text("Connecting")).top() > Stage::rect(title).bottom());
        set("code", "0427");
        // A figure each
        QCOMPARE(texts(), 6);
        QVERIFY(Stage::rect(text("0")).top() > Stage::rect(text("Connecting")).bottom());
        QVERIFY(Stage::rect(text("0")).right() <= Stage::rect(text("4")).left());
        QVERIFY(text("0")->property("font").value<QFont>().pixelSize() > 40);
        set("code", "");
        set("detail", "");
        QCOMPARE(Stage::rect(title), place);
        QCOMPARE(texts(), 1);

        set("hint", "Leave the game");
        QCOMPARE(Stage::rect(text("Leave the game")).bottom(), 560.0);
        QCOMPARE(Stage::rect(title), place);
        set("warning", "It may be slow");
        QVERIFY(stage.item("warning")->isVisible());
        QVERIFY(Stage::rect(stage.item("warning")).contains(Stage::rect(text("It may be slow"))));
        QVERIFY(Stage::rect(stage.item("warning")).bottom() < Stage::rect(text("Leave the game")).top());
        QCOMPARE(Stage::rect(title), place);
        set("hint", "");
        QCOMPARE(Stage::rect(stage.item("warning")).bottom(), 560.0);
    }

    void waitingFits_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QSize>("size");
        for (const char* language : {"en", "it", "longer"}) {
            for (const QSize size : {QSize(1280, 600), QSize(640, 480)}) {
                QTest::addRow("%s-%dx%d", language, size.width(), size.height()) << language << size;
            }
        }
    }

    // The page of a PIN and that of a stream with a warning, for a name of 60 letters, also in one word
    void waitingFits()
    {
        QFETCH(QString, language);
        QFETCH(QSize, size);
        const auto say = [&](const char* english, const char* italian) {
            return language == "it" ? QString(italian) : language == "longer" ? Longer().translate("", english, "", -1) : QString(english);
        };
        const QString name = "The Extraordinary Adventures of a Rather Small Opossum Part 2";
        for (const QString& who : {name, QString(60, 'W')}) {
            for (const bool pairs : {true, false}) {
                Stage stage("KitWaiting { objectName: \"waiting\" }", size);
                QVERIFY2(stage.ready(), qPrintable(stage.error()));
                QQuickItem* waiting = stage.item("waiting");
                if (pairs) {
                    waiting->setProperty("title", say("Pair with %1", "Associa %1").arg(who));
                    waiting->setProperty("detail", say("Enter this PIN on the PC.", "Inserisci questo PIN sul PC."));
                    waiting->setProperty("code", "0427");
                } else {
                    waiting->setProperty("title", say("Starting %1...", "Avvio di %1...").arg(who));
                    waiting->setProperty("detail", say("Connecting to the PC...", "Connessione al PC..."));
                    waiting->setProperty("hint", say("Stream menu: Control+Option+Shift+\\ - Leave the game: Control+Option+Shift+Q",
                                                     "Menu dello streaming: Control+Option+Shift+\\ - Lascia il gioco: Control+Option+Shift+Q"));
                    waiting->setProperty("warning", say("Your PC doesn't support HDR decoding with this codec, so the game is streamed without HDR. Choose another codec in Settings.",
                                                        "Il tuo PC non supporta la decodifica HDR con questo codec, quindi il gioco viene trasmesso senza HDR. Scegli un altro codec."));
                }
                save(stage.settle(), qPrintable(QString("waiting-%1-%2-%3-%4").arg(language).arg(size.width())
                                                .arg(who == name ? "words" : "word", pairs ? "pin" : "warning")));
                verifyNothingCut(stage.window->contentItem());
                verifyApart(waiting, pairs ? 6 : 4);
                const QRectF window(QPointF(0, 0), size);
                stage.find([&](QQuickItem* item) {
                    if (item->isVisible() && item->inherits("QQuickText") && !window.contains(Stage::rect(item))) {
                        qWarning() << "Outside:" << item->property("text").toString();
                    }
                    return false;
                });
            }
        }
    }

    // Help is no answer: Return says OK and Escape closes, and neither opens the browser
    void messageHelp()
    {
        QDesktopServices::setUrlHandler("https", this, "openUrl");
        const auto restore = qScopeGuard([] {
            QDesktopServices::unsetUrlHandler("https");
            FakeSystemProperties::s_HasBrowser = true;
        });
        m_Urls.clear();
        const QByteArray body = R"(
            KitButton { objectName: "opener"; text: "Opener"; onClicked: dialog.open() }
            KitMessage {
                id: dialog; objectName: "dialog"; title: "Title"; text: "What <b>happened</b>"
                helpUrl: "https:/" + "/example.com/help"
                onClosed: host.log += "closed;"
            })";
        {
            Stage stage(body);
            QVERIFY2(stage.ready(), qPrintable(stage.error()));
            QObject* dialog = stage.object("dialog");
            QCOMPARE(dialog->property("message").toString(), QString("What <b>happened</b>"));
            for (Qt::Key key : {Qt::Key_Return, Qt::Key_Escape}) {
                stage.focus(stage.item("opener"));
                stage.key(Qt::Key_Return);
                stage.settle();
                QCOMPARE(stage.focusedText(), QString("OK"));
                QVERIFY(stage.control("Help"));
                stage.key(key);
                QCOMPARE(stage.takeLog(), QString("closed;"));
                QCOMPARE(stage.focusedName(), QString("opener"));
                QCOMPARE(m_Urls, QStringList());
            }
            // By keys, as a controller does
            stage.key(Qt::Key_Return);
            stage.settle();
            stage.key(Qt::Key_Up);
            QCOMPARE(stage.focusedText(), QString("Help"));
            stage.key(Qt::Key_Return);
            QCOMPARE(m_Urls, QStringList{"https://example.com/help"});
            QCOMPARE(stage.takeLog(), QString("closed;"));
            QCOMPARE(stage.focusedName(), QString("opener"));

            dialog->setProperty("helpUrl", "");
            stage.open("dialog");
            QVERIFY(stage.control("OK"));
            QVERIFY(!stage.control("Help"));
        }
        FakeSystemProperties::s_HasBrowser = false;
        Stage stage(body);
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.open("dialog");
        QVERIFY(stage.control("OK"));
        QVERIFY(!stage.control("Help"));
    }

    void longErrorScrolls_data()
    {
        QTest::addColumn<bool>("help");
        QTest::newRow("with help") << true;
        QTest::newRow("without help") << false;
    }

    // It starts at its beginning, keys lead to its end and back, and OK is always there
    void longErrorScrolls()
    {
        QFETCH(bool, help);
        Stage stage(R"(
            KitMessage { objectName: "dialog"; title: "The stream ended"; text: "A PC can say a lot. ".repeat(150) })", {640, 480});
        QVERIFY2(stage.ready(), qPrintable(stage.error()));
        stage.object("dialog")->setProperty("helpUrl", help ? "https://example.com/help" : "");
        stage.open("dialog");
        QQuickItem* scroller = stage.find([](QQuickItem* item) { return item->isVisible() && item->inherits("QQuickFlickable"); });
        QVERIFY(scroller);
        const auto y = [&] { return scroller->property("contentY").toReal(); };
        const qreal end = scroller->property("contentHeight").toReal() - scroller->height();
        QVERIFY(end > 100);
        QCOMPARE(y(), 0.0);
        const auto verifyOk = [&] {
            const QRectF ok = Stage::rect(stage.control("OK"));
            QVERIFY(QRectF(0, 0, 640, 480).contains(ok));
            QVERIFY(Stage::rect(scroller).bottom() <= ok.top());
        };
        verifyOk();
        verifyNothingCut(stage.window->contentItem());
        save(stage.settle(), help ? "longError-help" : "longError");
        for (int i = 0; i < 30 && y() < end; i++) {
            stage.key(Qt::Key_Down);
        }
        QCOMPARE(y(), end);
        for (int i = 0; i < 30 && y() > 0; i++) {
            stage.key(Qt::Key_Up);
        }
        QCOMPARE(y(), 0.0);
        verifyOk();
        stage.key(Qt::Key_Escape);
        QVERIFY(!stage.object("dialog")->property("visible").toBool());
    }

public:
    Q_INVOKABLE void openUrl(const QUrl& url) { m_Urls += url.toString(); }

private:
    QStringList m_Urls;

    // Beside the builds, named after the run
    static void save(const QImage& picture, const char* name)
    {
        const QString run = QString("qt%1-%2").arg(QT_VERSION_MAJOR)
                                .arg(qgetenv("QT_QUICK_BACKEND") == "software" ? "software" : "gpu");
        QDir folder(QCoreApplication::applicationDirPath() + "/../../pictures");
        QVERIFY(folder.mkpath("."));
        QVERIFY(picture.save(folder.filePath(QString("%1-%2.png").arg(run, name))));
    }

    static bool read(const QString& path, QString& text)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            return false;
        }
        text = QString::fromUtf8(file.readAll());
        return true;
    }
};

QTEST_MAIN(TestKit)
#include "tst_kit.moc"
