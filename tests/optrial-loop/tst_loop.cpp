#include <QtTest>
#include <QFontInfo>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <SDL.h>
#include <SDL_syswm.h>

#include <functional>

#include "trialfonts.h"
#include "trialmenuwindow.h"

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

// The real menu over an SDL window. Only SDL's event loop runs, inside a Qt event handler, as in Session::exec().
// The handling of events, of opening and of closing repeats what Session does, since Session itself needs a host.
class TestLoop : public QObject
{
    Q_OBJECT

private:
    static const int k_Frame = 1; // code of the user event that draws a frame

    SDL_Window* m_window = nullptr;
    SDL_Renderer* m_renderer = nullptr;
    SDL_TimerID m_frameTimer = 0;
    TrialMenuWindow* m_menu = nullptr;
    int m_frames = 0;
    int m_menuFrames = 0;
    bool m_focusRightAfterClose = false;

    void handle(const SDL_Event& event)
    {
        switch (event.type) {
        case SDL_USEREVENT:
            m_frames++;
            SDL_SetRenderDrawColor(m_renderer, 0x1F, Uint8(0x4A + m_frames % 60), 0x3D, 0xFF);
            SDL_RenderClear(m_renderer);
            SDL_RenderPresent(m_renderer);
            break;
        case SDL_WINDOWEVENT:
            if (event.window.event == SDL_WINDOWEVENT_MOVED || event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                m_menu->setStreamRect(windowRect());
            }
            else if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED && m_menu->isOpen()) {
                m_menu->view()->raise();
                m_menu->view()->requestActivate();
            }
            break;
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP:
            m_menu->handleControllerButton(event.cbutton);
            break;
        }
    }

    // Never runs Qt's own event loop
    bool loopUntil(const std::function<bool()>& done, int timeoutMs = 3000)
    {
        QElapsedTimer timer;
        timer.start();
        while (!done()) {
            if (timer.elapsed() > timeoutMs) {
                return false;
            }
            SDL_Event event;
            if (SDL_WaitEventTimeout(&event, 50)) {
                handle(event);
            }
        }
        return true;
    }

    void loopFor(int ms)
    {
        loopUntil([] { return false; }, ms);
    }

    QRect windowRect() const
    {
        int x, y, width, height;
        SDL_GetWindowPosition(m_window, &x, &y);
        SDL_GetWindowSize(m_window, &width, &height);
        return QRect(x, y, width, height);
    }

    // For a failure: whose window is in front, and how long ago someone last used the PC
    static QByteArray whoIsInFront()
    {
#ifdef Q_OS_WIN
        HWND front = GetForegroundWindow();
        wchar_t name[100] = {};
        GetClassNameW(front, name, 100);
        DWORD process = 0;
        GetWindowThreadProcessId(front, &process);
        LASTINPUTINFO input = {sizeof(LASTINPUTINFO), 0};
        GetLastInputInfo(&input);
        return QString("in front: %1 (%2), last input %3 ms ago")
                .arg(QString::fromWCharArray(name), process == GetCurrentProcessId() ? "ours" : "another program")
                .arg(GetTickCount() - input.dwTime).toUtf8();
#else
        return QByteArray();
#endif
    }

    bool streamHasKeyboard() const { return SDL_GetKeyboardFocus() == m_window; }
    QQuickItem* root() const { return m_menu->view()->rootObject(); }
    QString focused() const { return root()->property("focusedItem").toString(); }

    bool menuInPlace() const
    {
        const QRect stream = windowRect();
        const QRect menu = m_menu->view()->geometry();
        return qAbs((menu.x() + menu.width() / 2) - (stream.x() + stream.width() / 2)) <= 1
                && menu.y() + menu.height() == stream.y() + stream.height() - 24;
    }

    // Until the menu has the keyboard and has been drawn
    void openMenu()
    {
        const int before = m_menuFrames;
        m_menu->open(windowRect());
        QVERIFY(m_menu->isOpen());
        QVERIFY2(loopUntil([&] { return QGuiApplication::focusWindow() == m_menu->view() && !streamHasKeyboard(); }),
                 "the menu didn't get the keyboard; " + whoIsInFront());
        QVERIFY2(loopUntil([&] { return m_menuFrames > before; }), "the menu wasn't drawn");
    }

#ifdef Q_OS_WIN
    HWND streamHandle() const
    {
        SDL_SysWMinfo info;
        SDL_VERSION(&info.version);
        return SDL_GetWindowWMInfo(m_window, &info) ? info.info.win.window : nullptr;
    }

    // A real key press. Only while one of our windows is in front, so that it can't reach another program.
    void pressKey(WORD key)
    {
        HWND front = GetForegroundWindow();
        QVERIFY(front == streamHandle() || front == reinterpret_cast<HWND>(m_menu->view()->winId()));
        INPUT inputs[2] = {};
        inputs[0].type = inputs[1].type = INPUT_KEYBOARD;
        inputs[0].ki.wVk = inputs[1].ki.wVk = key;
        inputs[0].ki.wScan = inputs[1].ki.wScan = WORD(MapVirtualKeyW(key, MAPVK_VK_TO_VSC));
        inputs[0].ki.dwFlags = key == VK_RIGHT ? KEYEVENTF_EXTENDEDKEY : 0;
        inputs[1].ki.dwFlags = inputs[0].ki.dwFlags | KEYEVENTF_KEYUP;
        QCOMPARE(SendInput(2, inputs, sizeof(INPUT)), UINT(2));
    }

    // The window on top in the middle of the menu
    bool menuIsOnTop() const
    {
        const QPoint middle = m_menu->view()->geometry().center();
        return WindowFromPoint({middle.x(), middle.y()}) == reinterpret_cast<HWND>(m_menu->view()->winId());
    }
#endif

    // What the screen shows, not only what Qt drew. Only the stream window's part of it.
    void screenPicture(const QString& name)
    {
        loopFor(300);
        const QRect r = windowRect();
        const QImage image = QGuiApplication::primaryScreen()->grabWindow(0, r.x(), r.y(), r.width(), r.height()).toImage();
        const QString backend = qEnvironmentVariable("QT_QUICK_BACKEND", "gpu");
        QVERIFY(image.save(QString("screen-%1-%2.png").arg(name, backend)));

        // The outline of the focused tile, 1.5 px outside its left side
        const QPoint outline = m_menu->view()->position() - r.topLeft() + QPoint(18 - 2, 76 + 33);
        QCOMPARE(image.pixelColor(outline).name(), QString("#f2a33a"));
    }

private slots:
    void initTestCase()
    {
        QCOMPARE(QGuiApplication::primaryScreen()->devicePixelRatio(), 1.0);
        QVERIFY(loadTrialFonts());
        QCOMPARE(QFontInfo(QFont("Figtree")).family(), QString("Figtree"));
        QCOMPARE(QFontInfo(QFont("Bricolage Grotesque")).family(), QString("Bricolage Grotesque"));

        // As in main.cpp
        SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
        QVERIFY2(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) == 0, SDL_GetError());

        // One window for all tests. While someone uses another program, Windows may refuse the keyboard to a
        // window of ours; nothing can be tested then.
        m_window = SDL_CreateWindow("Pheme trial menu test", 100, 100, 1280, 720, SDL_WINDOW_RESIZABLE);
        QVERIFY2(m_window, SDL_GetError());
        m_renderer = SDL_CreateRenderer(m_window, -1, 0);
        QVERIFY2(m_renderer, SDL_GetError());
        SDL_RaiseWindow(m_window);
        QElapsedTimer waiting;
        waiting.start();
        while (!streamHasKeyboard() && waiting.elapsed() < 3000) {
            SDL_Event event;
            SDL_WaitEventTimeout(&event, 50);
        }
        QVERIFY2(streamHasKeyboard(), "Windows refused the keyboard to the test's window. Leave the PC alone and try again; " + whoIsInFront());
    }

    void cleanupTestCase()
    {
        SDL_DestroyRenderer(m_renderer);
        SDL_DestroyWindow(m_window);
        SDL_Quit();
    }

    void init()
    {
        m_frameTimer = SDL_AddTimer(16, [](Uint32 interval, void*) -> Uint32 {
            SDL_Event event = {};
            event.type = SDL_USEREVENT;
            event.user.code = k_Frame;
            SDL_PushEvent(&event);
            return interval;
        }, nullptr);

        QElapsedTimer loading;
        loading.start();
        m_menu = new TrialMenuWindow();
        qInfo("menu loaded in %lld ms", static_cast<long long>(loading.elapsed()));
        m_menuFrames = 0;
        connect(m_menu->view(), &QQuickWindow::frameSwapped, this, [this] { m_menuFrames++; });
        connect(m_menu, &TrialMenuWindow::closed, this, [this] {
            if (QGuiApplication::focusWindow() != nullptr) {
                SDL_RaiseWindow(m_window);
            }
            m_focusRightAfterClose = streamHasKeyboard();
        });

        SDL_SetWindowFullscreen(m_window, 0);
        SDL_SetWindowPosition(m_window, 100, 100);
        SDL_SetWindowSize(m_window, 1280, 720);
        loopFor(100);
        QVERIFY2(streamHasKeyboard(), "the stream window doesn't have the keyboard; " + whoIsInFront());
    }

    void cleanup()
    {
        m_menu->close(); // gives the keyboard back
        delete m_menu;
        m_menu = nullptr;
        SDL_RemoveTimer(m_frameTimer);
        SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    }

    void paintsAndMovesWithTheLoop()
    {
        openMenu();
        QVERIFY(menuInPlace());
        QCOMPARE(focused(), QString("microphone"));
#ifdef Q_OS_WIN
        QVERIFY(menuIsOnTop());
        screenPicture("window");

        // The stream goes on being drawn, and each key press gets its frame
        const int streamFrames = m_frames;
        for (const char* expected : {"mouse", "fullscreen", "stats", "more"}) {
            const int before = m_menuFrames;
            pressKey(VK_RIGHT);
            QVERIFY(loopUntil([&] { return focused() == expected && m_menuFrames > before; }));
        }
        QVERIFY(m_frames > streamFrames);
        qInfo("worst focus ms %lld", static_cast<long long>(m_menu->worstFocusMs()));

        pressKey(VK_RETURN);
        QVERIFY(loopUntil([this] { return root()->property("expanded").toBool(); }));
        QVERIFY(loopUntil([this] { return menuInPlace(); }));
        loopFor(200);
        pressKey(VK_ESCAPE);
        QVERIFY(loopUntil([this] { return !root()->property("expanded").toBool(); }));
        QVERIFY(m_menu->isOpen());
        pressKey(VK_ESCAPE);
        QVERIFY(loopUntil([this] { return !m_menu->isOpen(); }));
        QVERIFY(m_focusRightAfterClose);
        loopFor(200);
        QVERIFY(streamHasKeyboard());
#endif
    }

    // Without frames, only the menu's own work wakes the loop
    void movesWithoutFrames()
    {
        SDL_RemoveTimer(m_frameTimer);
        openMenu();
#ifdef Q_OS_WIN
        const int before = m_menuFrames;
        pressKey(VK_RIGHT);
        QVERIFY(loopUntil([&] { return focused() == "mouse" && m_menuFrames > before; }));
#endif
    }

    void reopensTenTimes()
    {
        for (int i = 0; i < 10; i++) {
            openMenu();
            QCOMPARE(focused(), QString("microphone"));
            m_menu->goBack();
            QVERIFY(!m_menu->isOpen());
            QVERIFY2(m_focusRightAfterClose, qPrintable(QString("round %1").arg(i)));
            loopFor(100);
            QVERIFY2(streamHasKeyboard(), qPrintable(QString("round %1").arg(i)));
        }
    }

#ifdef Q_OS_WIN
    // Moved by the system, as when the user drags it. SDL sends no event for its own SDL_SetWindowPosition().
    void followsTheWindow()
    {
        openMenu();
        const QRect stream = windowRect();
        const QRect menu = m_menu->view()->geometry();
        RECT outer;
        QVERIFY(GetWindowRect(streamHandle(), &outer));

        SetWindowPos(streamHandle(), nullptr, outer.left + 60, outer.top + 30, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        QVERIFY(loopUntil([&] { return m_menu->view()->geometry() == menu.translated(60, 30); }));
        QCOMPARE(windowRect(), stream.translated(60, 30));

        SetWindowPos(streamHandle(), nullptr, 0, 0, outer.right - outer.left - 580, outer.bottom - outer.top - 120,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        QVERIFY(loopUntil([&] { return windowRect().size() == QSize(700, 600) && m_menu->view()->width() <= 700 && menuInPlace(); }));
        QVERIFY(windowRect().contains(m_menu->view()->geometry()));
    }
#endif

    void borderlessAtDesktopSize()
    {
        QCOMPARE(SDL_SetWindowFullscreen(m_window, SDL_WINDOW_FULLSCREEN_DESKTOP), 0);
        QVERIFY(loopUntil([this] { return windowRect() == QGuiApplication::primaryScreen()->geometry(); }));
        loopFor(300);
        openMenu();
        QVERIFY(menuInPlace());
#ifdef Q_OS_WIN
        QVERIFY(menuIsOnTop());
        screenPicture("fullscreen");
#endif
        m_menu->goBack();
        QVERIFY(m_focusRightAfterClose);
        loopFor(200);
        QVERIFY(streamHasKeyboard());
    }

    // As with the menu's Full screen tile: afterwards the menu is in place, on top and has the keyboard
    void switchesFullScreenWhileOpen()
    {
        openMenu();
        for (Uint32 flag : {Uint32(SDL_WINDOW_FULLSCREEN_DESKTOP), Uint32(0)}) {
            QCOMPARE(SDL_SetWindowFullscreen(m_window, flag), 0);
            loopFor(500);
            QCOMPARE(SDL_GetWindowFlags(m_window) & SDL_WINDOW_FULLSCREEN_DESKTOP, flag);
            QVERIFY(m_menu->isOpen());
            QVERIFY(menuInPlace());
            QVERIFY(!streamHasKeyboard());
            QCOMPARE(QGuiApplication::focusWindow(), static_cast<QWindow*>(m_menu->view()));
#ifdef Q_OS_WIN
            QVERIFY(menuIsOnTop());
#endif
        }
        m_menu->goBack();
        QVERIFY(m_focusRightAfterClose);
    }

    // SDL drops a controller's buttons while none of its windows has the keyboard, so Session allows
    // background events for as long as the menu is open
    void controllerReachesTheMenu()
    {
        const int device = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                                     SDL_CONTROLLER_BUTTON_MAX, 0);
        QVERIFY2(device >= 0, SDL_GetError());
        SDL_GameController* controller = SDL_GameControllerOpen(device);
        QVERIFY2(controller, SDL_GetError());
        SDL_Joystick* joystick = SDL_GameControllerGetJoystick(controller);
        const auto press = [&](int button) {
            SDL_JoystickSetVirtualButton(joystick, button, SDL_PRESSED);
            loopFor(100);
            SDL_JoystickSetVirtualButton(joystick, button, SDL_RELEASED);
            loopFor(100);
        };

        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "0");
        openMenu();
        press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        const QString withoutHint = focused();
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        const QString withHint = focused();
        press(SDL_CONTROLLER_BUTTON_B);
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "0");

        SDL_GameControllerClose(controller);
        SDL_JoystickDetachVirtual(device);
        QCOMPARE(withoutHint, QString("microphone"));
        QCOMPARE(withHint, QString("mouse"));
        QVERIFY(!m_menu->isOpen());
        QVERIFY(m_focusRightAfterClose);
    }

    // As at the end of a stream with the menu open
    void windowGoesAwayAfterTheMenu()
    {
        openMenu();
        m_menu->close();
        QVERIFY(m_focusRightAfterClose);
        loopFor(50);
    }
};

int main(int argc, char* argv[])
{
    SDL_SetMainReady();
    QGuiApplication app(argc, argv);
    int result = 1;
    QTimer::singleShot(0, &app, [&] {
        TestLoop test;
        result = QTest::qExec(&test, argc, argv);
        app.quit();
    });
    app.exec();
    return result;
}

#include "tst_loop.moc"
