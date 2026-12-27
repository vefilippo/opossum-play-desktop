#include "settingstest.h"

#include <QDir>
#include <QKeyEvent>
#include <QLocale>
#include <QSettings>

#include <SDL.h>

#include "appfonts.h"
#include "quietwindow.h"

static QQmlEngine* g_Engine;

// Everything Qt and QML complained about since the last test
static QStringList g_Warnings;
static QtMessageHandler g_TestLibHandler;

static void collectWarnings(QtMsgType type, const QMessageLogContext& context, const QString& text)
{
    if (type != QtDebugMsg && type != QtInfoMsg) {
        g_Warnings += text;
    }
    g_TestLibHandler(type, context, text);
}

FakeSystemProperties& fakeSystem()
{
    static FakeSystemProperties fake;
    return fake;
}

FakeComputerManager& fakeComputers()
{
    static FakeComputerManager fake;
    return fake;
}

FakeClipboardManager& fakeClipboard()
{
    static FakeClipboardManager fake;
    return fake;
}

FakeGamepadNavigation& fakeGamepads()
{
    static FakeGamepadNavigation fake;
    return fake;
}

QQmlEngine* sharedEngine()
{
    return g_Engine;
}

StreamingPreferences* prefs()
{
    return StreamingPreferences::get(g_Engine);
}

bool microphoneIsOpen()
{
    // The preferences start SDL's audio to open the microphone and stop it when they close it
    return SDL_WasInit(SDL_INIT_AUDIO) != 0;
}

template<typename T>
static void registerSingleton(const char* name, T* object)
{
    QQmlEngine::setObjectOwnership(object, QQmlEngine::CppOwnership);
    qmlRegisterSingletonType<T>(name, 1, 0, name, [object](QQmlEngine*, QJSEngine*) -> QObject* { return object; });
}

bool prepareSettingsTest()
{
    // As in the app
    qputenv("QSG_RENDER_LOOP", "basic");
    // Direct3D waits up to a second for each frame that is grabbed but not shown
    qputenv("QT_D3D_MAX_FRAME_LATENCY", "0");

    // SDL's dummy driver records silence and knows no real device. Without it, no test may run.
    qputenv("SDL_AUDIODRIVER", "dummy");
    SDL_SetMainReady();
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        qCritical("No SDL audio: %s", SDL_GetError());
        return false;
    }
    const bool dummy = qstrcmp(SDL_GetCurrentAudioDriver(), "dummy") == 0;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    if (!dummy) {
        qCritical("SDL would open the real microphone");
    }
    return dummy;
}

void finishSettingsTest()
{
    delete g_Engine;
    g_Engine = nullptr;
}

void SettingsTest::initTestCase()
{
    g_TestLibHandler = qInstallMessageHandler(collectWarnings);
    // The active window loses the focus and the mouse when another program takes over
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [](QWindow* window) {
        if (window && QGuiApplication::platformName() != "offscreen") {
            g_Warnings += "A test window became the active one";
        }
    });
    QVERIFY(loadAppFonts());

    // One for all tests, as the preferences keep the first one they get
    g_Engine = new QQmlEngine;
    registerSingleton("SystemProperties", &fakeSystem());
    registerSingleton("ComputerManager", &fakeComputers());
    registerSingleton("ClipboardManager", &fakeClipboard());
    registerSingleton("SdlGamepadKeyNavigation", &fakeGamepads());
    registerSingleton("StreamingPreferences", prefs());
}

void SettingsTest::init()
{
    QSettings().clear();
    prefs()->reload();
    // As with the app in English, whatever this computer speaks
    QLocale::setDefault(QLocale("en"));
    static_cast<SystemValues&>(fakeSystem()) = SystemValues();
    static_cast<ComputerValues&>(fakeComputers()) = ComputerValues();
    static_cast<ClipboardValues&>(fakeClipboard()) = ClipboardValues();
    static_cast<GamepadValues&>(fakeGamepads()) = GamepadValues();
}

void SettingsTest::cleanup()
{
    const QStringList warnings = g_Warnings;
    g_Warnings.clear();
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    QVERIFY2(!microphoneIsOpen(), "The microphone was left open");
}

Stage::Stage(const QString& group, QSize size)
    : Stage(Qml{"SettingsPage { anchors.fill: parent; focus: true; group: \"" + group.toUtf8()
                + "\"; onBack: window.log += \"back \" }"}, size)
{
}

Stage::Stage(const Qml& qml, QSize size)
    : m_Component(g_Engine)
{
    m_Component.setData(QByteArray("import QtQuick 2.15\n"
                        "import QtQuick.Templates 2.15 as T\n"
                        "import \"qrc:/gui/kit\"\n"
                        "import \"qrc:/gui/settings\"\n")
                        + qml.imports +
                        "Item { id: window; property string log; property bool pollingActive: false\n"
                        "width: " + QByteArray::number(size.width())
                        + "; height: " + QByteArray::number(size.height()) + "\n" + qml.body + "\n}\n",
                        QUrl("qrc:/stage.qml"));
    host = m_Component.isReady() ? m_Component.create() : nullptr;
    if (!host) {
        return;
    }
    QQuickView* view = new QQuickView(g_Engine, nullptr);
    window = view;
    view->setResizeMode(QQuickView::SizeRootObjectToView);
    view->setContent(m_Component.url(), &m_Component, host);
    view->resize(size);
    if (showQuietly(window)) {
        settle();
    }
}

Stage::Stage(const QUrl& file)
    : m_Component(g_Engine, file)
{
    host = m_Component.isReady() ? m_Component.create() : nullptr;
    window = qobject_cast<QQuickWindow*>(host);
    if (window && QTest::qWaitForWindowActive(window)) {
        settle();
    }
}

Stage::~Stage()
{
    delete window;
}

QString Stage::takeLog()
{
    const QString log = host->property("log").toString();
    host->setProperty("log", QString());
    return log;
}

QImage Stage::settle()
{
    // Positioners place their items just before a frame is drawn
    QImage picture;
    for (int i = 0; i < 3; i++) {
        QCoreApplication::processEvents();
        picture = window->grabWindow();
    }
    return picture;
}

void Stage::savePicture(const QString& name)
{
    const QString run = QString("qt%1-%2").arg(QT_VERSION_MAJOR)
                            .arg(qgetenv("QT_QUICK_BACKEND") == "software" ? "software" : "gpu");
    const QDir folder(QCoreApplication::applicationDirPath() + "/../../pictures");
    QVERIFY(folder.mkpath("."));
    QVERIFY(settle().save(folder.filePath(QString("%1-%2.png").arg(run, name))));
}

QQuickItem* Stage::find(const std::function<bool(QQuickItem*)>& matches, QQuickItem* root) const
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

QQuickItem* Stage::item(const QString& name, QQuickItem* root) const
{
    return find([&](QQuickItem* item) { return item->objectName() == name; }, root);
}

QQuickItem* Stage::control(const QString& text, QQuickItem* root) const
{
    return find([&](QQuickItem* item) {
        return item->isVisible() && item->activeFocusOnTab() && item->property("text").toString() == text;
    }, root);
}

QQuickItem* Stage::group() const
{
    QQuickItem* loader = item("group");
    return loader ? loader->property("item").value<QQuickItem*>() : nullptr;
}

void Stage::open(const QString& group)
{
    click(item("nav-" + group));
    settle();
}

bool Stage::hasRing(QQuickItem* control) const
{
    return control && find([](QQuickItem* item) { return item->objectName() == "focusRing" && item->isVisible(); }, control);
}

void Stage::repeatKey(Qt::Key key)
{
    for (QEvent::Type type : {QEvent::KeyRelease, QEvent::KeyPress}) {
        QKeyEvent event(type, key, Qt::NoModifier, QString(), true);
        QCoreApplication::sendEvent(window, &event);
    }
}

void Stage::click(QQuickItem* item)
{
    QVERIFY2(item, "Nothing to click");
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, rect(item).center().toPoint());
}

QRectF Stage::rect(const QQuickItem* item)
{
    return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
}
