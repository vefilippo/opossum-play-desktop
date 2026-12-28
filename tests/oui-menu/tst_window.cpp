// The stream menu's window: where it goes, how it takes keys and controller buttons, and how it closes.
// The menu in it is StandInMenu.qml. The windows are real ones, outside every screen (quietwindow.h);
// what needs an active window runs without a screen.
#include <QtTest>

#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickView>

#include <SDL.h>

#include "isolatedsettings.h"
#include "quietwindow.h"
#include "streaming/menu/streammenuwindow.h"

static QStringList s_Warnings;
static QtMessageHandler s_TestLibHandler;

static void collectWarnings(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    // Said by the platform without a screen for every window that is raised
    const bool expected = message == "This plugin does not support raise()"
                          && QGuiApplication::platformName() == "offscreen";
    if (type != QtDebugMsg && type != QtInfoMsg && !expected) {
        s_Warnings += message;
    }
    s_TestLibHandler(type, context, message);
}

// What the window takes from its context object
class FakeState : public QObject
{
    Q_OBJECT

signals:
    void actionChosen(const QString& action, int index);
};

class TestWindow : public QObject
{
    Q_OBJECT

private:
    // Left of every screen. With no screen there, pixels and logical units share their origin.
    const QRect m_Stream{-6000, 100, 1280, 720};
    FakeState* m_State = nullptr;
    StreamMenuWindow* m_Menu = nullptr;

    void send(int button, bool down)
    {
        SDL_ControllerButtonEvent event = {};
        event.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
        event.button = Uint8(button);
        event.state = down ? SDL_PRESSED : SDL_RELEASED;
        m_Menu->handleControllerButton(event);
    }

    void press(int button)
    {
        send(button, true);
        send(button, false);
    }

    void openMenu(const QRect& stream, qreal scale = 1.0)
    {
        m_Menu->open(stream, scale);
        QVERIFY(QTest::qWaitForWindowExposed(m_Menu->view()));
        QVERIFY(isOutOfSight(m_Menu->view()));
    }

    QQuickItem* root() const { return m_Menu->view()->rootObject(); }
    QString current() const { return root()->property("current").toString(); }
    bool expanded() const { return root()->property("expanded").toBool(); }
    void expand() { root()->setProperty("expanded", true); }
    static int bottomOf(const QRect& r) { return r.y() + r.height(); }

    static QString fonts() { return QFINDTESTDATA("../../app/res/fonts"); }

    // The physical Ctrl key, as Qt names it
#ifdef Q_OS_MACOS
    const Qt::KeyboardModifiers m_Shortcut = Qt::MetaModifier | Qt::AltModifier | Qt::ShiftModifier;
#else
    const Qt::KeyboardModifiers m_Shortcut = Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier;
#endif

    void sendKey(bool down, int key, Qt::KeyboardModifiers modifiers, bool repeat = false, bool usBackslashPosition = false)
    {
        quint32 scanCode = 1, virtualKey = 1;
        if (usBackslashPosition) {
#ifdef Q_OS_MACOS
            virtualKey = 0x2A;
#else
            scanCode = 0x2B;
#endif
        }
        QKeyEvent event(down ? QEvent::KeyPress : QEvent::KeyRelease, key, modifiers,
                        scanCode, virtualKey, 0, QString(), repeat);
        QCoreApplication::sendEvent(root(), &event);
    }

private slots:
    void initTestCase()
    {
        s_TestLibHandler = qInstallMessageHandler(collectWarnings);
    }

    void init()
    {
        m_State = new FakeState();
        m_Menu = new StreamMenuWindow(QUrl::fromLocalFile(QFINDTESTDATA("StandInMenu.qml")), m_State);
        QVERIFY(root());
        // Shown quietly once, the window stays quiet at every later opening
        if (QGuiApplication::platformName() != "offscreen") {
            QVERIFY(showQuietly(m_Menu->view()));
            m_Menu->view()->hide();
        }
    }

    void cleanup()
    {
        delete m_Menu;
        m_Menu = nullptr;
        delete m_State;
        m_State = nullptr;
        const QStringList warnings = s_Warnings;
        s_Warnings.clear();
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }

    void opensAtBottomCentre()
    {
        QVERIFY(!m_Menu->isOpen());
        openMenu(m_Stream);
        QVERIFY(m_Menu->isOpen());
        const Qt::WindowFlags wanted = Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint;
        QCOMPARE(m_Menu->view()->flags() & wanted, wanted);
        QCOMPARE(m_Menu->view()->color(), QColor(Qt::transparent));
        const QRect g = m_Menu->view()->geometry();
        QCOMPARE(g.size(), QSize(900, 160));
        QCOMPARE(g.x() + g.width() / 2, m_Stream.x() + m_Stream.width() / 2);
        QCOMPARE(bottomOf(g), bottomOf(m_Stream) - 24);
        QCOMPARE(current(), QString("microphone"));
    }

    void growsUpwards()
    {
        openMenu(m_Stream);
        const QRect before = m_Menu->view()->geometry();
        expand();
        QTRY_COMPARE(m_Menu->view()->height(), 400);
        QCOMPARE(bottomOf(m_Menu->view()->geometry()), bottomOf(before));
        root()->setProperty("expanded", false);
        QTRY_COMPARE(m_Menu->view()->geometry(), before);
    }

    // The rectangle is in SDL pixels, the window in Qt's logical units
    void placedAtScale_data()
    {
        QTest::addColumn<qreal>("scale");
        QTest::addColumn<QRect>("pixels");
        QTest::newRow("100 %") << 1.0 << QRect(-6000, 100, 1280, 720);
        QTest::newRow("125 %") << 1.25 << QRect(-7500, 125, 1600, 900);
        QTest::newRow("150 %") << 1.5 << QRect(-9000, 150, 1920, 1080);
    }

    void placedAtScale()
    {
        QFETCH(qreal, scale);
        QFETCH(QRect, pixels);
        openMenu(pixels, scale);
        QCOMPARE(m_Menu->view()->geometry(), QRect(-6000 + (1280 - 900) / 2, 100 + 720 - 24 - 160, 900, 160));

        // The room inside the stream is in logical units too
        QCOMPARE(root()->property("availableWidth").toInt(), 1280 - 48);
        QCOMPARE(root()->property("availableHeight").toInt(), 720 - 48);
    }

    // Two monitors side by side, the second at 150 %. The one without a screen has only one, at (0, 0).
    void toLogical_data()
    {
        QTest::addColumn<QRect>("pixels");
        QTest::addColumn<qreal>("scale");
        QTest::addColumn<QRect>("logical");
        QTest::newRow("first screen") << QRect(100, 100, 1280, 720) << 1.0 << QRect(100, 100, 1280, 720);
        QTest::newRow("second screen") << QRect(2220, 150, 1500, 900) << 1.5 << QRect(2120, 100, 1000, 600);
        QTest::newRow("all of the second screen") << QRect(1920, 0, 2880, 1620) << 1.5 << QRect(1920, 0, 1920, 1080);
        QTest::newRow("no screen") << QRect(-9000, 150, 1920, 1080) << 1.5 << QRect(-6000, 100, 1280, 720);
        QTest::newRow("scale not known") << QRect(2220, 150, 1500, 900) << 0.0 << QRect(2220, 150, 1500, 900);
        QTest::newRow("negative scale") << QRect(2220, 150, 1500, 900) << -1.0 << QRect(2220, 150, 1500, 900);
    }

    void toLogical()
    {
        QFETCH(QRect, pixels);
        QFETCH(qreal, scale);
        QFETCH(QRect, logical);
        const QList<QRect> screens = {QRect(0, 0, 1920, 1080), QRect(1920, 0, 2880, 1620)};
        QCOMPARE(StreamMenuWindow::toLogical(pixels, scale, screens), logical);
    }

    void followsStream()
    {
        openMenu(m_Stream);
        const QRect before = m_Menu->view()->geometry();
        m_Menu->setStream(m_Stream.translated(50, 30), 1.0);
        QTRY_COMPARE(m_Menu->view()->geometry(), before.translated(50, 30));
        const QRect tight(-6000, 100, 640, 480);
        m_Menu->setStream(tight, 1.0);
        QTRY_COMPARE(m_Menu->view()->width(), 640 - 48);
        QVERIFY(tight.contains(m_Menu->view()->geometry()));
        // The stream moves to a screen with another scale
        m_Menu->setStream(QRect(-9000, 150, 1920, 1080), 1.5);
        QTRY_COMPARE(m_Menu->view()->geometry(), before);
    }

    void forwardsActions()
    {
        QSignalSpy chosen(m_Menu, &StreamMenuWindow::actionChosen);
        openMenu(m_Stream);
        press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        press(SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        press(SDL_CONTROLLER_BUTTON_A);
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen.at(0).at(0).toString(), QString("mouse"));
        QCOMPARE(chosen.at(0).at(1).toInt(), -1);
        QVERIFY(m_Menu->isOpen());
    }

    void controllerWorksWithoutWindowFocus()
    {
        if (!isWithoutScreen(fonts())) {
            return;
        }
        openMenu(m_Stream);
        OtherProgram other(m_Menu->view());
        QVERIFY(other.isActive());
        press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        QCOMPARE(current(), QString("mouse"));
    }

    void activateTakesTheKeyboardBack()
    {
        if (!isWithoutScreen(fonts())) {
            return;
        }
        openMenu(m_Stream);
        OtherProgram other(m_Menu->view());
        QVERIFY(other.isActive());
        m_Menu->activate();
        QTRY_VERIFY(m_Menu->view()->isActive());
    }

    void closesOnRelease()
    {
        openMenu(m_Stream);
        expand();
        send(SDL_CONTROLLER_BUTTON_B, true);
        QCOMPARE(expanded(), true);
        send(SDL_CONTROLLER_BUTTON_B, false);
        QCOMPARE(expanded(), false);
        send(SDL_CONTROLLER_BUTTON_B, true);
        QVERIFY(m_Menu->isOpen());
        send(SDL_CONTROLLER_BUTTON_B, false);
        QVERIFY(!m_Menu->isOpen());
    }

    // Some platforms report a held key as repeated releases and presses
    void heldEscapeClosesOnlyWhenLetGo()
    {
        openMenu(m_Stream);
        sendKey(true, Qt::Key_Escape, Qt::NoModifier);
        sendKey(false, Qt::Key_Escape, Qt::NoModifier, true);
        sendKey(true, Qt::Key_Escape, Qt::NoModifier, true);
        QVERIFY(m_Menu->isOpen());
        sendKey(false, Qt::Key_Escape, Qt::NoModifier);
        QVERIFY(!m_Menu->isOpen());
    }

    void goBackGoesOneLevel()
    {
        QSignalSpy closed(m_Menu, &StreamMenuWindow::closed);
        m_Menu->goBack();
        QCOMPARE(closed.count(), 0);
        openMenu(m_Stream);
        expand();
        m_Menu->goBack();
        QCOMPARE(expanded(), false);
        QVERIFY(m_Menu->isOpen());
        m_Menu->goBack();
        QVERIFY(!m_Menu->isOpen());
        QVERIFY(!m_Menu->view()->isVisible());
        QCOMPARE(closed.count(), 1);
        m_Menu->close();
        QCOMPARE(closed.count(), 1);
    }

    void shortcutGoesOneLevel_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<bool>("usBackslashPosition");
        QTest::newRow("backslash") << int(Qt::Key_Backslash) << false;
        QTest::newRow("bar, as Shift makes it") << int(Qt::Key_Bar) << false;
        QTest::newRow("another symbol in the US backslash position") << int(Qt::Key_section) << true;
    }

    void shortcutGoesOneLevel()
    {
        QFETCH(int, key);
        QFETCH(bool, usBackslashPosition);
        QSignalSpy closed(m_Menu, &StreamMenuWindow::closed);
        openMenu(m_Stream);
        expand();

        sendKey(true, key, m_Shortcut, false, usBackslashPosition);
        sendKey(false, key, m_Shortcut, false, usBackslashPosition);
        QCOMPARE(expanded(), false);
        QVERIFY(m_Menu->isOpen());

        // The modifiers may be let go first
        sendKey(true, key, m_Shortcut, false, usBackslashPosition);
        QVERIFY(m_Menu->isOpen());
        sendKey(false, key, Qt::NoModifier, false, usBackslashPosition);
        QVERIFY(!m_Menu->isOpen());
        QCOMPARE(closed.count(), 1);
    }

    void shortcutFromTheWindow()
    {
        if (!isWithoutScreen(fonts())) {
            return;
        }
        openMenu(m_Stream);
        QTRY_VERIFY(m_Menu->view()->isActive());
        QTest::keyClick(m_Menu->view(), Qt::Key_Bar, m_Shortcut);
        QVERIFY(!m_Menu->isOpen());
    }

    void heldShortcutActsOnce()
    {
        openMenu(m_Stream);
        expand();
        sendKey(true, Qt::Key_Bar, m_Shortcut);
        for (int i = 0; i < 5; i++) {
            sendKey(false, Qt::Key_Bar, m_Shortcut, true);
            sendKey(true, Qt::Key_Bar, m_Shortcut, true);
        }
        QCOMPARE(expanded(), true);
        sendKey(false, Qt::Key_Bar, m_Shortcut);
        QCOMPARE(expanded(), false);
        QVERIFY(m_Menu->isOpen());
    }

    // The press that opened the menu went to SDL; its repeats and its release may arrive here
    void openingShortcutDoesNotClose()
    {
        openMenu(m_Stream);
        sendKey(true, Qt::Key_Bar, m_Shortcut, true);
        sendKey(false, Qt::Key_Bar, m_Shortcut);
        QVERIFY(m_Menu->isOpen());
    }

#ifdef Q_OS_WIN
    // Qt reports the first repeat of a key it hasn't seen going down as a new press
    void openingShortcutDoesNotCloseNative()
    {
        openMenu(m_Stream);
        HWND window = reinterpret_cast<HWND>(m_Menu->view()->winId());
        const LPARAM position = 1 | (0x2B << 16);
        const LPARAM wasDown = 0x40000000;
        const LPARAM release = LPARAM(0xC0000000);
        const WPARAM key = MapVirtualKeyW(0x2B, MAPVK_VSC_TO_VK);

        // Only this thread sees these modifiers as held
        BYTE before[256], held[256];
        QVERIFY(GetKeyboardState(before));
        memcpy(held, before, sizeof(held));
        for (int modifier : {VK_CONTROL, VK_LCONTROL, VK_MENU, VK_LMENU, VK_SHIFT, VK_LSHIFT}) {
            held[modifier] = 0x80;
        }
        QVERIFY(SetKeyboardState(held));
        SendMessageW(window, WM_KEYDOWN, key, position | wasDown);
        SendMessageW(window, WM_KEYUP, key, position | release);
        QCoreApplication::processEvents(); // Qt queues key messages
        const bool openAfterRepeat = m_Menu->isOpen();
        SendMessageW(window, WM_KEYDOWN, key, position);
        SendMessageW(window, WM_KEYUP, key, position | release);
        QCoreApplication::processEvents();
        const bool openAfterPress = m_Menu->isOpen();
        SetKeyboardState(before);

        QVERIFY(openAfterRepeat);
        QVERIFY(!openAfterPress);
    }
#endif

    void backslashAloneDoesNothing()
    {
        openMenu(m_Stream);
        expand();
        for (Qt::KeyboardModifiers modifiers : {Qt::KeyboardModifiers(Qt::NoModifier),
                                                m_Shortcut & ~Qt::KeyboardModifiers(Qt::AltModifier)}) {
            sendKey(true, Qt::Key_Backslash, modifiers, false, true);
            sendKey(false, Qt::Key_Backslash, modifiers, false, true);
        }
        QCOMPARE(expanded(), true);
        QVERIFY(m_Menu->isOpen());
    }

    // Some of these are still held from the combination that opened the menu
    void ignoresShortcutButtons()
    {
        QSignalSpy chosen(m_Menu, &StreamMenuWindow::actionChosen);
        openMenu(m_Stream);
        for (int button : {SDL_CONTROLLER_BUTTON_Y, SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
                           SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_BACK}) {
            send(button, false);
            press(button);
        }
        QVERIFY(m_Menu->isOpen());
        QCOMPARE(current(), QString("microphone"));
        QCOMPARE(chosen.count(), 0);
    }

    void reopens()
    {
        for (int i = 0; i < 20; i++) {
            openMenu(m_Stream);
            QVERIFY(m_Menu->view()->isVisible());
            QCOMPARE(expanded(), false);
            QCOMPARE(current(), QString("microphone"));
            QCOMPARE(m_Menu->view()->size(), QSize(900, 160));
            QCOMPARE(bottomOf(m_Menu->view()->geometry()), bottomOf(m_Stream) - 24);
            press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
            expand();
            m_Menu->close();
            QVERIFY(!m_Menu->isOpen());
        }
    }

    // As with Alt+F4
    void closedFromOutside()
    {
        QSignalSpy closed(m_Menu, &StreamMenuWindow::closed);
        openMenu(m_Stream);
        QVERIFY(!m_Menu->view()->close());
        QVERIFY(!m_Menu->isOpen());
        QCOMPARE(closed.count(), 1);
        openMenu(m_Stream);
        QVERIFY(m_Menu->isOpen());
    }
};

int main(int argc, char* argv[])
{
    const IsolatedSettings isolated(argv[0], "tst_window");
    if (!isolated.isValid()) {
        return 1;
    }
    SDL_SetMainReady();
    // Scaled as the app scales
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QGuiApplication app(argc, argv);
    TestWindow test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_window.moc"
