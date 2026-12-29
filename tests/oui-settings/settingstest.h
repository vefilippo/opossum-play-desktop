#pragma once

#include <QtTest>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QQuickWindow>
#include <QRect>
#include <QSize>
#include <QUrl>

#include <functional>

#include "isolatedsettings.h"
#include "settings/streamingpreferences.h"

// What the tests of the Settings page share. A test file looks like this:
//
//     #include "settingstest.h"
//     class TestA : public SettingsTest
//     {
//         Q_OBJECT
//     private slots:
//         void vsyncIsWritten()
//         {
//             fakeSystem().supportsHdr = false;       // before the page is made
//             Stage stage("picture");
//             QVERIFY2(stage.ready(), qPrintable(stage.error()));
//             stage.click(stage.item("enableVsync"));
//             QCOMPARE(prefs()->enableVsync, false);
//         }
//     };
//     SETTINGS_TEST_MAIN(TestA)
//     #include "tst_a.moc"
//
// Before each test the stored settings are empty, the preferences have their defaults and the fakes
// theirs. A test fails on any warning from Qt or QML. The preferences are the real ones; the
// microphone is SDL's dummy one. A test file that needs an init() or cleanup() of its own calls the
// one here from it.

// What the page asks of the computer. Set values before making the Stage: as in the app, the page
// doesn't notice later changes. Only the screens are read again each time Picture is opened.
struct SystemValues
{
    // As in the app, one too large to stream has no size, only a rate, and comes after the others
    struct Screen { QRect native; QRect safeArea; int refreshRate; };

    bool hasDesktopEnvironment = true;
    bool hasBrowser = true;
    bool hasDiscordIntegration = true;
    bool hasHardwareAcceleration = true;
    bool isRunningXWayland = false;
    bool isWow64 = false;
    QString friendlyNativeArchName = "ARM64";
    // The names of the controllers that aren't recognised
    QString unmappedGamepads;
    bool rendererAlwaysFullScreen = false;
    bool supportsHdr = true;
    QSize maximumResolution;
    QString versionString = "1.2.3";
    // How often the page asked to look at the screens again
    int displayRefreshes = 0;
    QList<Screen> screens = {{QRect(0, 0, 1920, 1080), QRect(0, 0, 1920, 1080), 60}};
};

class FakeSystemProperties : public QObject, public SystemValues
{
    Q_OBJECT
    Q_PROPERTY(bool hasDesktopEnvironment MEMBER hasDesktopEnvironment CONSTANT)
    Q_PROPERTY(bool hasBrowser MEMBER hasBrowser CONSTANT)
    Q_PROPERTY(bool hasDiscordIntegration MEMBER hasDiscordIntegration CONSTANT)
    Q_PROPERTY(bool hasHardwareAcceleration MEMBER hasHardwareAcceleration CONSTANT)
    Q_PROPERTY(bool isRunningXWayland MEMBER isRunningXWayland CONSTANT)
    Q_PROPERTY(bool isWow64 MEMBER isWow64 CONSTANT)
    Q_PROPERTY(QString friendlyNativeArchName MEMBER friendlyNativeArchName CONSTANT)
    Q_PROPERTY(QString unmappedGamepads MEMBER unmappedGamepads CONSTANT)
    Q_PROPERTY(bool rendererAlwaysFullScreen MEMBER rendererAlwaysFullScreen CONSTANT)
    Q_PROPERTY(bool supportsHdr MEMBER supportsHdr CONSTANT)
    Q_PROPERTY(QSize maximumResolution MEMBER maximumResolution CONSTANT)
    Q_PROPERTY(QString versionString MEMBER versionString CONSTANT)

public:
    Q_INVOKABLE void refreshDisplays() { displayRefreshes++; }
    Q_INVOKABLE QRect getNativeResolution(int index) { return screen(index).native; }
    Q_INVOKABLE QRect getSafeAreaResolution(int index) { return screen(index).safeArea; }
    Q_INVOKABLE int getRefreshRate(int index) { return screen(index).refreshRate; }

private:
    Screen screen(int index) const { return screens.value(index, Screen{QRect(), QRect(), 0}); }
};

struct ComputerValues
{
    // "startPolling", "stopPollingAsync", "add <address>", "export <url> <passphrase>", "import <url> <passphrase>"
    QStringList calls;
    // What an export or import answers: empty when it worked
    QString credentialError;
};

class FakeComputerManager : public QObject, public ComputerValues
{
    Q_OBJECT

public:
    Q_INVOKABLE void startPolling() { calls += "startPolling"; }
    Q_INVOKABLE void stopPollingAsync() { calls += "stopPollingAsync"; }
    Q_INVOKABLE void addNewHostManually(const QString& address) { calls += "add " + address; }
    Q_INVOKABLE QString exportCredentialFile(const QUrl& file, const QString& passphrase)
    {
        calls += QString("export %1 %2").arg(file.toString(), passphrase);
        return credentialError;
    }
    Q_INVOKABLE QString importCredentialFile(const QUrl& file, const QString& passphrase)
    {
        calls += QString("import %1 %2").arg(file.toString(), passphrase);
        return credentialError;
    }

signals:
    // The answer to addNewHostManually()
    void computerAddCompleted(bool success, bool detectedPortBlocking);
    // For the page that quits a game: undefined, or what went wrong
    void quitAppCompleted(QVariant error);
};

struct ClipboardValues
{
    bool isEnabled = false;
    int maxContentSizeMB = 1;
    bool showNotifications = true;
    // "isEnabled 1", "maxContentSizeMB 5", ...: every write, also of the same value
    QStringList writes;
};

class FakeClipboardManager : public QObject, public ClipboardValues
{
    Q_OBJECT
    Q_PROPERTY(bool isEnabled MEMBER isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(int maxContentSizeMB MEMBER maxContentSizeMB WRITE setMaxContentSizeMB NOTIFY maxContentSizeMBChanged)
    Q_PROPERTY(bool showNotifications MEMBER showNotifications WRITE setShowNotifications NOTIFY showNotificationsChanged)

public:
    void setEnabled(bool on) { writes += QString("isEnabled %1").arg(on); isEnabled = on; emit enabledChanged(); }
    void setMaxContentSizeMB(int size) { writes += QString("maxContentSizeMB %1").arg(size); maxContentSizeMB = size; emit maxContentSizeMBChanged(); }
    void setShowNotifications(bool on) { writes += QString("showNotifications %1").arg(on); showNotifications = on; emit showNotificationsChanged(); }

signals:
    void enabledChanged();
    void maxContentSizeMBChanged();
    void showNotificationsChanged();
};

struct GamepadValues
{
    int gamepads = 0;
    // The last setUiNavMode(): 0 or 1, -1 when there was none
    int uiNavMode = -1;
};

class FakeGamepadNavigation : public QObject, public GamepadValues
{
    Q_OBJECT

public:
    Q_INVOKABLE void enable() {}
    Q_INVOKABLE void disable() {}
    Q_INVOKABLE void notifyWindowFocus(bool) {}
    Q_INVOKABLE void setUiNavMode(bool on) { uiNavMode = on; }
    Q_INVOKABLE int getConnectedGamepads() { return gamepads; }
};

FakeSystemProperties& fakeSystem();
FakeComputerManager& fakeComputers();
FakeClipboardManager& fakeClipboard();
FakeGamepadNavigation& fakeGamepads();

// The one all tests share
QQmlEngine* sharedEngine();

// The real preferences, with their store in a temporary folder
StreamingPreferences* prefs();

// Whether the preferences have a capture device open now. Needs enableMicrophone.
bool microphoneIsOpen();

// A window with the Settings page, or other QML, in it
class Stage
{
public:
    // The page alone, with this group open: picture sound input controller sharing app advanced
    explicit Stage(const QString& group, QSize size = {1280, 600});

    // Any QML, inside an item called "window" that has a "log" to write to and "pollingActive" like
    // the app's window. "imports" are lines before it.
    struct Qml { QByteArray body; QByteArray imports; };
    explicit Stage(const Qml& qml, QSize size = {1280, 600});

    // A file that makes a window of its own, such as main.qml. It shows itself: only for a program
    // that runs with "offscreen".
    explicit Stage(const QUrl& file);

    ~Stage();
    Q_DISABLE_COPY(Stage)

    bool ready() const { return window && window->contentItem()->hasActiveFocus(); }
    QString error() const { return m_Component.errorString(); }

    // What the page said: "back " for each back()
    QString takeLog();

    // Lets everything take its place and returns a picture
    QImage settle();

    // Saves a picture of the window as <build folder>/tst_x/pictures/<run>-<name>.png
    void savePicture(const QString& name);

    // The first match, with items in reading order
    QQuickItem* find(const std::function<bool(QQuickItem*)>& matches, QQuickItem* root = nullptr) const;

    // By objectName: a control has the name of its preference, its KitRow that name with "Row" added
    QQuickItem* item(const QString& name, QQuickItem* root = nullptr) const;

    // A visible control by what is written on it, for example an option of a KitChoice:
    // control("1080p", item("resolution"))
    QQuickItem* control(const QString& text, QQuickItem* root = nullptr) const;

    // The open group
    QQuickItem* group() const;
    // Opens another one with a click in the sidebar
    void open(const QString& group);

    void focus(QQuickItem* item) { QVERIFY2(item, "Nothing to focus"); item->forceActiveFocus(Qt::TabFocusReason); }
    QQuickItem* focused() const { return window->activeFocusItem(); }
    QString focusedName() const { return focused() ? focused()->objectName() : QString(); }
    bool hasRing(QQuickItem* control) const;

    void key(Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) { QTest::keyClick(window, key, modifiers); }
    // What a key that is held down sends
    void repeatKey(Qt::Key key);
    void click(QQuickItem* item);

    static QRectF rect(const QQuickItem* item);

    QQuickWindow* window = nullptr;
    QObject* host = nullptr;

private:
    QQmlComponent m_Component;
};

class SettingsTest : public QObject
{
    Q_OBJECT

protected slots:
    void initTestCase();
    void init();
    void cleanup();
};

// Before the program object is made. False if the tests would not be safe to run.
bool prepareSettingsTest();
void finishSettingsTest();

#define SETTINGS_TEST_MAIN(TestClass)                                  \
    int main(int argc, char* argv[])                                   \
    {                                                                  \
        const IsolatedSettings isolated(argv[0], #TestClass);          \
        if (!isolated.isValid() || !prepareSettingsTest()) {           \
            return 1;                                                  \
        }                                                              \
        QGuiApplication app(argc, argv);                               \
        int result;                                                    \
        {                                                              \
            TestClass test;                                            \
            result = QTest::qExec(&test, argc, argv);                  \
        }                                                              \
        finishSettingsTest();                                          \
        return result;                                                 \
    }
