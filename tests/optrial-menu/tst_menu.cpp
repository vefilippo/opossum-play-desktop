#include <QtTest>
#include <QFontInfo>
#include <QImage>
#include <QQuickItem>
#include <QQuickView>
#include <SDL.h>

#include "trialfonts.h"
#include "trialmenuwindow.h"

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

// The menu's log lines, kept while a LogCapture exists
static QStringList s_log;

struct LogCapture
{
    static inline QtMessageHandler previous = nullptr;

    static void handle(QtMsgType type, const QMessageLogContext& context, const QString& message)
    {
        if (type == QtInfoMsg && message.startsWith("OP-TRIAL menu ")) {
            s_log << message;
        }
        previous(type, context, message);
    }

    LogCapture() { s_log.clear(); previous = qInstallMessageHandler(handle); }
    ~LogCapture() { qInstallMessageHandler(previous); }
};

class TestMenu : public QObject
{
    Q_OBJECT

private:
    const QRect m_stream{100, 100, 1280, 720};
    TrialMenuWindow* m_menu = nullptr;

    void send(int button, bool down)
    {
        SDL_ControllerButtonEvent event = {};
        event.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
        event.button = Uint8(button);
        event.state = down ? SDL_PRESSED : SDL_RELEASED;
        m_menu->handleControllerButton(event);
    }

    void press(int button)
    {
        send(button, true);
        send(button, false);
    }

    void openMenu(const QRect& stream)
    {
        root()->setProperty("gameName", "Star Courier");
        root()->setProperty("pcName", "Living-room PC");
        m_menu->open(stream);
        QVERIFY(QTest::qWaitForWindowExposed(m_menu->view()));
    }

    void expand()
    {
        for (int i = 0; i < 4; i++) {
            press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        }
        press(SDL_CONTROLLER_BUTTON_A);
        QCOMPARE(expanded(), true);
    }

    // The physical Ctrl key, as Qt names it
#ifdef Q_OS_MACOS
    const Qt::KeyboardModifiers m_shortcut = Qt::MetaModifier | Qt::AltModifier | Qt::ShiftModifier;
#else
    const Qt::KeyboardModifiers m_shortcut = Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier;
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

    QObject* root() const { return m_menu->view()->rootObject(); }
    QString focused() const { return root()->property("focusedItem").toString(); }
    bool expanded() const { return root()->property("expanded").toBool(); }
    static int bottomOf(const QRect& r) { return r.y() + r.height(); }

    static int logged(const QString& pattern)
    {
        return s_log.filter(QRegularExpression("^OP-TRIAL menu " + pattern + "$")).size();
    }

    // Delegates have no QObject parent in the menu, so findChild() can't see them
    static QQuickItem* find(QQuickItem* from, const QString& name)
    {
        if (from->objectName() == name) {
            return from;
        }
        const QList<QQuickItem*> children = from->childItems();
        for (QQuickItem* child : children) {
            if (QQuickItem* found = find(child, name)) {
                return found;
            }
        }
        return nullptr;
    }

    void verifyInsideView(const QString& name)
    {
        QQuickItem* item = find(m_menu->view()->rootObject(), name);
        QVERIFY2(item, qPrintable(name));
        QVERIFY2(item->isVisible(), qPrintable(name));
        QRectF box = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        QVERIFY2(!box.isEmpty(), qPrintable(name));
        QVERIFY2(QRectF(QPointF(), QSizeF(m_menu->view()->size())).contains(box), qPrintable(name));
    }

    // Saves a picture for the eye, and checks that the focus outline was really drawn
    void picture(const QString& state)
    {
        // Right after the menu has grown, the drawing surface keeps its old size until the next frame
        QSignalSpy frames(m_menu->view(), &QQuickWindow::frameSwapped);
        m_menu->view()->update();
        QVERIFY(frames.wait());
        QImage image = m_menu->view()->grabWindow();
        QCOMPARE(image.size(), m_menu->view()->size() * m_menu->view()->devicePixelRatio());
        QString backend = qEnvironmentVariable("QT_QUICK_BACKEND", "gpu");
        QVERIFY(image.save(QString("menu-%1-%2.png").arg(state, backend)));

        QQuickItem* item = find(m_menu->view()->rootObject(), focused());
        QVERIFY(item);
        QPointF left = item->mapToScene(QPointF(-1.5, item->height() / 2)) * image.devicePixelRatio();
        QCOMPARE(image.pixelColor(left.toPoint()).name(), QString("#f2a33a"));
    }

private slots:
    // As in the app. OPTRIAL_SYSTEM_FONTS=1 leaves them out: the menu must also fit without them.
    void initTestCase()
    {
        if (!qEnvironmentVariableIsSet("OPTRIAL_SYSTEM_FONTS")) {
            QVERIFY(loadTrialFonts());
            QCOMPARE(QFontInfo(QFont("Figtree")).family(), QString("Figtree"));
            QCOMPARE(QFontInfo(QFont("Bricolage Grotesque")).family(), QString("Bricolage Grotesque"));
        }
    }

    void init() { m_menu = new TrialMenuWindow(); }

    void cleanup()
    {
        delete m_menu;
        m_menu = nullptr;
    }

    void opensAtBottomCentre()
    {
        QVERIFY(!m_menu->isOpen());
        openMenu(m_stream);
        QVERIFY(m_menu->isOpen());
        QRect g = m_menu->view()->geometry();
        QCOMPARE(g.width(), 900);
        QVERIFY(qAbs((g.x() + g.width() / 2) - (m_stream.x() + m_stream.width() / 2)) <= 1);
        QVERIFY(qAbs(bottomOf(g) - (bottomOf(m_stream) - 24)) <= 1);
        QCOMPARE(focused(), QString("microphone"));
        QCOMPARE(expanded(), false);
        // The row reaches both sides evenly
        QQuickItem* last = find(m_menu->view()->rootObject(), "more");
        QQuickItem* leave = find(m_menu->view()->rootObject(), "leave");
        QVERIFY(last && leave);
        QCOMPARE(last->mapToScene(QPointF(last->width(), 0)).x(), leave->mapToScene(QPointF(leave->width(), 0)).x());
        picture("one-row");
    }

    void logsSizesAtEveryOpening()
    {
        LogCapture capture;
        openMenu(m_stream);
        const QSize size = m_menu->view()->size();
        const QString line = QString("stream 1280x720 menu %1x%2 dpr %3")
                .arg(size.width()).arg(size.height()).arg(m_menu->view()->devicePixelRatio());
        QCOMPARE(logged(QRegularExpression::escape(line)), 1);
        m_menu->close();
        openMenu(m_stream);
        QCOMPARE(logged(QRegularExpression::escape(line)), 2);
    }

    void logsFirstFrameOncePerOpening()
    {
        LogCapture capture;
        QSignalSpy frames(m_menu->view(), &QQuickWindow::frameSwapped);
        for (int opening = 1; opening <= 2; opening++) {
            openMenu(m_stream);
            QTRY_COMPARE(logged("first frame ms \\d+"), opening);
            // Later frames add nothing
            const int before = frames.count();
            m_menu->view()->update();
            QTRY_VERIFY(frames.count() > before);
            QCOMPARE(logged("first frame ms \\d+"), opening);
            m_menu->close();
        }
        QCOMPARE(logged("closed without a frame"), 0);
    }

    void logsClosingWithoutAFrame()
    {
        LogCapture capture;
        // No events are processed in between, so nothing can be drawn
        m_menu->open(m_stream);
        m_menu->close();
        QCOMPARE(logged("closed without a frame"), 1);
        QCOMPARE(logged("first frame ms \\d+"), 0);

        // The next opening starts again
        openMenu(m_stream);
        QTRY_COMPARE(logged("first frame ms \\d+"), 1);
        m_menu->close();
        QCOMPARE(logged("closed without a frame"), 1);
    }

    void logsActiveChangesWhileOpen()
    {
        LogCapture capture;
        openMenu(m_stream);
        QVERIFY(QTest::qWaitForWindowActive(m_menu->view()));
        QCOMPARE(logged("active 1"), 1);
        QCOMPARE(logged("active 0"), 0);

        QWindow other;
        other.setGeometry(150, 150, 300, 200);
        other.show();
        other.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&other));
        QTRY_COMPARE(logged("active 0"), 1);

        m_menu->view()->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(m_menu->view()));
        QTRY_COMPARE(logged("active 1"), 2);

        // Losing the keyboard by closing is not reported
        m_menu->close();
        QTest::qWait(100);
        QCOMPARE(logged("active 0"), 1);
    }

    void movesWithController()
    {
        openMenu(m_stream);
        press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        QCOMPARE(focused(), QString("fullscreen"));
        press(SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        QCOMPARE(focused(), QString("mouse"));
    }

    void movesWithKeyboard()
    {
        openMenu(m_stream);
        QVERIFY(QTest::qWaitForWindowActive(m_menu->view()));
        for (int i = 0; i < 4; i++) {
            QTest::keyClick(m_menu->view(), Qt::Key_Right);
        }
        QCOMPARE(focused(), QString("more"));
    }

    void controllerWorksWithoutWindowFocus()
    {
        openMenu(m_stream);
        QWindow other;
        other.setGeometry(150, 150, 300, 200);
        other.show();
        other.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&other));
        press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        QCOMPARE(focused(), QString("mouse"));
    }

    void expandsUpwards()
    {
        openMenu(m_stream);
        QRect before = m_menu->view()->geometry();
        expand();
        QTRY_VERIFY(m_menu->view()->geometry().y() < before.y());
        QRect after = m_menu->view()->geometry();
        QCOMPARE(bottomOf(after), bottomOf(before));
        QVERIFY(after.y() >= m_stream.y());
        QCOMPARE(focused(), QString("more"));
        picture("expanded");

        press(SDL_CONTROLLER_BUTTON_A);
        QCOMPARE(expanded(), false);
        QTRY_COMPARE(m_menu->view()->geometry(), before);
    }

    void backGoesOneLevel()
    {
        QSignalSpy closed(m_menu, &TrialMenuWindow::closed);
        openMenu(m_stream);
        expand();
        press(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        press(SDL_CONTROLLER_BUTTON_B);
        QCOMPARE(expanded(), false);
        QCOMPARE(focused(), QString("more"));
        QVERIFY(m_menu->isOpen());
        QCOMPARE(closed.count(), 0);
        press(SDL_CONTROLLER_BUTTON_B);
        QVERIFY(!m_menu->isOpen());
        QVERIFY(!m_menu->view()->isVisible());
        QCOMPARE(closed.count(), 1);
        m_menu->close();
        QCOMPARE(closed.count(), 1);
    }

    void closesOnRelease()
    {
        openMenu(m_stream);
        expand();
        send(SDL_CONTROLLER_BUTTON_B, true);
        QCOMPARE(expanded(), true);
        send(SDL_CONTROLLER_BUTTON_B, false);
        QCOMPARE(expanded(), false);
        send(SDL_CONTROLLER_BUTTON_B, true);
        QVERIFY(m_menu->isOpen());
        send(SDL_CONTROLLER_BUTTON_B, false);
        QVERIFY(!m_menu->isOpen());
    }

    // Some platforms report a held key as repeated releases and presses
    void heldEscapeClosesOnlyWhenLetGo()
    {
        openMenu(m_stream);
        QKeyEvent down(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QKeyEvent repeatedUp(QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier, QString(), true);
        QKeyEvent repeatedDown(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier, QString(), true);
        QKeyEvent up(QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier);
        QCoreApplication::sendEvent(root(), &down);
        QCoreApplication::sendEvent(root(), &repeatedUp);
        QCoreApplication::sendEvent(root(), &repeatedDown);
        QVERIFY(m_menu->isOpen());
        QCoreApplication::sendEvent(root(), &up);
        QVERIFY(!m_menu->isOpen());
    }

    void goBackGoesOneLevel()
    {
        QSignalSpy closed(m_menu, &TrialMenuWindow::closed);
        m_menu->goBack();
        QCOMPARE(closed.count(), 0);
        openMenu(m_stream);
        expand();
        m_menu->goBack();
        QCOMPARE(expanded(), false);
        QVERIFY(m_menu->isOpen());
        m_menu->goBack();
        QVERIFY(!m_menu->isOpen());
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
        QSignalSpy closed(m_menu, &TrialMenuWindow::closed);
        openMenu(m_stream);
        expand();

        sendKey(true, key, m_shortcut, false, usBackslashPosition);
        sendKey(false, key, m_shortcut, false, usBackslashPosition);
        QCOMPARE(expanded(), false);
        QVERIFY(m_menu->isOpen());

        // The modifiers may be let go first
        sendKey(true, key, m_shortcut, false, usBackslashPosition);
        QVERIFY(m_menu->isOpen());
        sendKey(false, key, Qt::NoModifier, false, usBackslashPosition);
        QVERIFY(!m_menu->isOpen());
        QCOMPARE(closed.count(), 1);
    }

    void shortcutFromTheWindow()
    {
        openMenu(m_stream);
        QVERIFY(QTest::qWaitForWindowActive(m_menu->view()));
        QTest::keyClick(m_menu->view(), Qt::Key_Bar, m_shortcut);
        QVERIFY(!m_menu->isOpen());
    }

    void heldShortcutActsOnce()
    {
        openMenu(m_stream);
        expand();
        sendKey(true, Qt::Key_Bar, m_shortcut);
        for (int i = 0; i < 5; i++) {
            sendKey(false, Qt::Key_Bar, m_shortcut, true);
            sendKey(true, Qt::Key_Bar, m_shortcut, true);
        }
        QCOMPARE(expanded(), true);
        sendKey(false, Qt::Key_Bar, m_shortcut);
        QCOMPARE(expanded(), false);
        QVERIFY(m_menu->isOpen());
    }

    // The press that opened the menu went to SDL; its repeats and its release may arrive here
    void openingShortcutDoesNotClose()
    {
        openMenu(m_stream);
        sendKey(true, Qt::Key_Bar, m_shortcut, true);
        sendKey(false, Qt::Key_Bar, m_shortcut);
        QVERIFY(m_menu->isOpen());
    }

#ifdef Q_OS_WIN
    // Qt reports the first repeat of a key it hasn't seen going down as a new press
    void openingShortcutDoesNotCloseNative()
    {
        openMenu(m_stream);
        QVERIFY(QTest::qWaitForWindowActive(m_menu->view()));
        HWND window = reinterpret_cast<HWND>(m_menu->view()->winId());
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
        bool openAfterRepeat = m_menu->isOpen();
        SendMessageW(window, WM_KEYDOWN, key, position);
        SendMessageW(window, WM_KEYUP, key, position | release);
        QCoreApplication::processEvents(); // Qt queues key messages
        bool openAfterPress = m_menu->isOpen();
        SetKeyboardState(before);

        QVERIFY(openAfterRepeat);
        QVERIFY(!openAfterPress);
    }
#endif

    void backslashAloneDoesNothing()
    {
        openMenu(m_stream);
        expand();
        for (Qt::KeyboardModifiers modifiers : {Qt::KeyboardModifiers(Qt::NoModifier),
                                                m_shortcut & ~Qt::KeyboardModifiers(Qt::AltModifier)}) {
            sendKey(true, Qt::Key_Backslash, modifiers, false, true);
            sendKey(false, Qt::Key_Backslash, modifiers, false, true);
        }
        QCOMPARE(expanded(), true);
        QVERIFY(m_menu->isOpen());
    }

    void ignoresReleaseWithoutPress()
    {
        QSignalSpy chosen(m_menu, &TrialMenuWindow::actionChosen);
        openMenu(m_stream);
        send(SDL_CONTROLLER_BUTTON_B, true);
        m_menu->close();
        openMenu(m_stream);
        send(SDL_CONTROLLER_BUTTON_B, false);
        QVERIFY(m_menu->isOpen());
        send(SDL_CONTROLLER_BUTTON_A, false);
        QCOMPARE(chosen.count(), 0);
    }

    void ignoresShortcutButtons()
    {
        QSignalSpy chosen(m_menu, &TrialMenuWindow::actionChosen);
        openMenu(m_stream);
        for (int button : {SDL_CONTROLLER_BUTTON_Y, SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
                           SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_BACK}) {
            send(button, false);
            press(button);
        }
        QVERIFY(m_menu->isOpen());
        QCOMPARE(expanded(), false);
        QCOMPARE(focused(), QString("microphone"));
        QCOMPARE(chosen.count(), 0);
    }

    void choosesAction()
    {
        QSignalSpy chosen(m_menu, &TrialMenuWindow::actionChosen);
        openMenu(m_stream);
        for (int i = 0; i < 3; i++) {
            press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        }
        press(SDL_CONTROLLER_BUTTON_A);
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen.at(0).at(0).toString(), QString("stats"));
        QVERIFY(m_menu->isOpen());
    }

    void arrowsReachEverything()
    {
        QSignalSpy chosen(m_menu, &TrialMenuWindow::actionChosen);
        openMenu(m_stream);
        press(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        QCOMPARE(focused(), QString("microphone"));
        press(SDL_CONTROLLER_BUTTON_DPAD_UP);
        QCOMPARE(focused(), QString("leave"));
        press(SDL_CONTROLLER_BUTTON_A);
        press(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        QCOMPARE(focused(), QString("microphone"));

        expand();
        press(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        QCOMPARE(focused(), QString("clipboard_fetch"));
        press(SDL_CONTROLLER_BUTTON_A);
        press(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        QCOMPARE(focused(), QString("clipboard_upload"));
        press(SDL_CONTROLLER_BUTTON_A);
        press(SDL_CONTROLLER_BUTTON_DPAD_UP);
        press(SDL_CONTROLLER_BUTTON_DPAD_UP);
        QCOMPARE(focused(), QString("more"));

        QStringList names;
        for (const QList<QVariant>& call : chosen) {
            names << call.at(0).toString();
        }
        QCOMPARE(names, QStringList({"leave", "clipboard_fetch", "clipboard_upload"}));
    }

    void choosesWithMouse()
    {
        QSignalSpy chosen(m_menu, &TrialMenuWindow::actionChosen);
        openMenu(m_stream);
        for (const QString& name : {QString("mouse"), QString("leave")}) {
            QQuickItem* item = find(m_menu->view()->rootObject(), name);
            QVERIFY(item);
            QPoint middle = item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
            QTest::mouseClick(m_menu->view(), Qt::LeftButton, Qt::NoModifier, middle);
            QCOMPARE(focused(), name);
            QCOMPARE(chosen.takeFirst().at(0).toString(), name);
        }
    }

    void showsState()
    {
        openMenu(m_stream);
        const QList<QPair<QString, QByteArray>> tiles = {{"microphone", "microphoneState"}, {"mouse", "mouseState"},
                                                         {"fullscreen", "fullscreenState"}, {"stats", "statsState"}};
        const QStringList defaults = {"On", "For games", "On", "Off"};
        for (int i = 0; i < tiles.size(); i++) {
            QQuickItem* state = find(find(m_menu->view()->rootObject(), tiles[i].first), "state");
            QVERIFY(state);
            QCOMPARE(state->property("text").toString(), defaults[i]);
            root()->setProperty(tiles[i].second, "Changed");
            QCOMPARE(state->property("text").toString(), QString("Changed"));
        }
    }

    void narrowStream()
    {
        const QStringList oneRow = {"microphone", "mouse", "fullscreen", "stats", "more", "leave"};
        QRect stream(0, 0, 640, 480);
        openMenu(stream);
        QVERIFY(stream.contains(m_menu->view()->geometry()));
        for (const QString& name : oneRow) {
            verifyInsideView(name);
        }
        picture("narrow");

        expand();
        QTRY_VERIFY(m_menu->view()->height() > 300);
        QVERIFY(stream.contains(m_menu->view()->geometry()));
        for (const QString& name : oneRow + QStringList({"clipboard_fetch", "clipboard_upload"})) {
            verifyInsideView(name);
        }
        for (const QString& name : {"clipboard_fetch", "clipboard_upload"}) {
            const QList<QQuickItem*> parts = find(m_menu->view()->rootObject(), name)->childItems();
            for (QQuickItem* part : parts) {
                QVERIFY2(!part->property("truncated").toBool(), qPrintable(name));
            }
        }
        picture("narrow-expanded");
    }

    // Too low for the expanded menu: it stays inside the stream and scrolls to what is focused
    void lowStream()
    {
        QRect stream(100, 100, 640, 300);
        openMenu(stream);
        expand();
        verifyInsideView("more");
        press(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        press(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        verifyInsideView("clipboard_upload");
        QTRY_VERIFY(stream.contains(m_menu->view()->geometry()));
    }

    void followsStream()
    {
        openMenu(m_stream);
        QRect before = m_menu->view()->geometry();
        m_menu->setStreamRect(m_stream.translated(50, 30));
        QTRY_COMPARE(m_menu->view()->geometry(), before.translated(50, 30));
        m_menu->setStreamRect(QRect(100, 100, 640, 480));
        QTRY_VERIFY(m_menu->view()->width() <= 640);
        QVERIFY(QRect(100, 100, 640, 480).contains(m_menu->view()->geometry()));
    }

    void reopens()
    {
        for (int i = 0; i < 20; i++) {
            openMenu(m_stream);
            QVERIFY(m_menu->view()->isVisible());
            QCOMPARE(expanded(), false);
            QCOMPARE(focused(), QString("microphone"));
            QCOMPARE(m_menu->view()->width(), 900);
            QCOMPARE(bottomOf(m_menu->view()->geometry()), bottomOf(m_stream) - 24);
            expand();
            m_menu->close();
            QVERIFY(!m_menu->isOpen());
        }
    }

    void closedFromOutside()
    {
        QSignalSpy closed(m_menu, &TrialMenuWindow::closed);
        openMenu(m_stream);
        QSignalSpy lastWindowClosed(qGuiApp, &QGuiApplication::lastWindowClosed);
        m_menu->view()->close();
        QVERIFY(!m_menu->isOpen());
        QCOMPARE(closed.count(), 1);
        // Qt would quit the app after the stream
        QCoreApplication::processEvents();
        QCOMPARE(lastWindowClosed.count(), 0);
        openMenu(m_stream);
        QVERIFY(m_menu->isOpen());
    }

    void measuresFocusTime()
    {
        openMenu(m_stream);
        QCOMPARE(m_menu->worstFocusMs(), qint64(-1));
        press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        QTRY_VERIFY(m_menu->worstFocusMs() >= 0);
        QVERIFY(m_menu->worstFocusMs() < 1000);
        QTest::ignoreMessage(QtInfoMsg, "OP-TRIAL menu closed");
        QTest::ignoreMessage(QtInfoMsg, QRegularExpression("^OP-TRIAL worst focus ms \\d+$"));
        m_menu->close();
    }
};

QTEST_MAIN(TestMenu)
#include "tst_menu.moc"
