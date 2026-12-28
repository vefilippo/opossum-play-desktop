// What the session holds back from the game and the input handler while the stream menu is open
// (menuinput.h). Only decisions: no SDL window, no PC.
#include <QtTest>

#define SDL_MAIN_HANDLED
#include "streaming/menu/menuinput.h"
#include <Limelight.h>

Q_DECLARE_METATYPE(SDL_Event)

static QStringList s_Warnings;
static QtMessageHandler s_TestLibHandler;

static void collectWarnings(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    if (type != QtDebugMsg && type != QtInfoMsg) {
        s_Warnings += message;
    }
    s_TestLibHandler(type, context, message);
}

static SDL_Event sdlEvent(Uint32 type)
{
    SDL_Event event;
    SDL_zero(event);
    event.type = type;
    return event;
}

// From the stream window, as SDL gives it when that window has the keyboard
static SDL_Event key(Uint32 type, SDL_Keycode sym, SDL_Scancode scancode, Uint16 mod)
{
    SDL_Event e = sdlEvent(type);
    e.key.windowID = 1;
    e.key.state = type == SDL_KEYDOWN ? SDL_PRESSED : SDL_RELEASED;
    e.key.keysym.sym = sym;
    e.key.keysym.scancode = scancode;
    e.key.keysym.mod = mod;
    return e;
}

static const Uint16 k_All = KMOD_LCTRL | KMOD_LALT | KMOD_LSHIFT;

class TestInput : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        s_TestLibHandler = qInstallMessageHandler(collectWarnings);
    }

    void cleanup()
    {
        const QStringList warnings = s_Warnings;
        s_Warnings.clear();
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }

    void heldBack_data()
    {
        QTest::addColumn<SDL_Event>("input");
        QTest::addColumn<bool>("heldBack");

        QTest::newRow("key press") << key(SDL_KEYDOWN, SDLK_w, SDL_SCANCODE_W, KMOD_NONE) << true;
        QTest::newRow("key press with Ctrl+Alt") << key(SDL_KEYDOWN, SDLK_DELETE, SDL_SCANCODE_DELETE, KMOD_LCTRL | KMOD_LALT) << true;
        QTest::newRow("key press with Ctrl+Shift") << key(SDL_KEYDOWN, SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, KMOD_LCTRL | KMOD_LSHIFT) << true;
        QTest::newRow("key press with Alt+Shift") << key(SDL_KEYDOWN, SDLK_TAB, SDL_SCANCODE_TAB, KMOD_LALT | KMOD_LSHIFT) << true;
        QTest::newRow("Ctrl+Alt+Shift+Q press") << key(SDL_KEYDOWN, SDLK_q, SDL_SCANCODE_Q, k_All) << false;
        QTest::newRow("right Ctrl+Alt+Shift+E press") << key(SDL_KEYDOWN, SDLK_e, SDL_SCANCODE_E, KMOD_RCTRL | KMOD_RALT | KMOD_RSHIFT) << false;
        // A key pressed in the menu window, which macOS also reports to SDL without a window: the menu
        // handles it itself, its own shortcut too
        SDL_Event inMenu = key(SDL_KEYDOWN, SDLK_BACKSLASH, SDL_SCANCODE_BACKSLASH, k_All);
        inMenu.key.windowID = 0;
        QTest::newRow("shortcut press in the menu window") << inMenu << true;
        QTest::newRow("key release") << key(SDL_KEYUP, SDLK_w, SDL_SCANCODE_W, KMOD_NONE) << false;

        QTest::newRow("mouse press") << sdlEvent(SDL_MOUSEBUTTONDOWN) << true;
        QTest::newRow("mouse release") << sdlEvent(SDL_MOUSEBUTTONUP) << false;
        QTest::newRow("mouse motion") << sdlEvent(SDL_MOUSEMOTION) << true;
        QTest::newRow("mouse wheel") << sdlEvent(SDL_MOUSEWHEEL) << true;
        QTest::newRow("finger down") << sdlEvent(SDL_FINGERDOWN) << true;
        QTest::newRow("finger motion") << sdlEvent(SDL_FINGERMOTION) << true;
        // It stays with the menu: the host had its touch cancelled when the menu opened
        QTest::newRow("finger up") << sdlEvent(SDL_FINGERUP) << true;

        QTest::newRow("controller button press") << sdlEvent(SDL_CONTROLLERBUTTONDOWN) << false;
        QTest::newRow("controller button release") << sdlEvent(SDL_CONTROLLERBUTTONUP) << false;
        QTest::newRow("controller axis") << sdlEvent(SDL_CONTROLLERAXISMOTION) << false;
#if SDL_VERSION_ATLEAST(2, 0, 14)
        QTest::newRow("controller sensor") << sdlEvent(SDL_CONTROLLERSENSORUPDATE) << true;
        QTest::newRow("touchpad down") << sdlEvent(SDL_CONTROLLERTOUCHPADDOWN) << true;
        QTest::newRow("touchpad motion") << sdlEvent(SDL_CONTROLLERTOUCHPADMOTION) << true;
        QTest::newRow("touchpad up") << sdlEvent(SDL_CONTROLLERTOUCHPADUP) << false;
#endif
        QTest::newRow("controller added") << sdlEvent(SDL_CONTROLLERDEVICEADDED) << false;
        QTest::newRow("window") << sdlEvent(SDL_WINDOWEVENT) << false;
        QTest::newRow("session's own") << sdlEvent(SDL_USEREVENT) << false;
        QTest::newRow("quit") << sdlEvent(SDL_QUIT) << false;
    }

    void heldBack()
    {
        QFETCH(SDL_Event, input);
        QFETCH(bool, heldBack);
        QCOMPARE(isHeldBackByMenu(input), heldBack);
    }

    // It reaches the input handler, which goes back one level in the menu
    void shortcutPassesWhileOpen()
    {
        const SDL_Event bySymbol = key(SDL_KEYDOWN, SDLK_BACKSLASH, SDL_SCANCODE_BACKSLASH, k_All);
        QVERIFY(isMenuShortcut(bySymbol.key));
        QVERIFY(!isHeldBackByMenu(bySymbol));

        // Where a US keyboard has the backslash, on a keyboard with another symbol there
        const SDL_Event byPlace = key(SDL_KEYDOWN, SDLK_UNKNOWN, SDL_SCANCODE_BACKSLASH, k_All);
        QVERIFY(isMenuShortcut(byPlace.key));
        QVERIFY(!isHeldBackByMenu(byPlace));

        QVERIFY(isMenuShortcut(key(SDL_KEYUP, SDLK_BACKSLASH, SDL_SCANCODE_BACKSLASH, k_All).key));
        QVERIFY(!isMenuShortcut(key(SDL_KEYDOWN, SDLK_BACKSLASH, SDL_SCANCODE_BACKSLASH, KMOD_LCTRL | KMOD_LALT).key));
        QVERIFY(!isMenuShortcut(key(SDL_KEYDOWN, SDLK_q, SDL_SCANCODE_Q, k_All).key));

        const SDL_Event withoutShift = key(SDL_KEYDOWN, SDLK_BACKSLASH, SDL_SCANCODE_BACKSLASH, KMOD_LCTRL | KMOD_LALT);
        QVERIFY(isHeldBackByMenu(withoutShift));
    }

    // The input handler sends a release only if the host got the press, so nothing stays held there
    void releasesPass()
    {
        QVERIFY(!isHeldBackByMenu(key(SDL_KEYUP, SDLK_BACKSLASH, SDL_SCANCODE_BACKSLASH, k_All)));
        QVERIFY(!isHeldBackByMenu(key(SDL_KEYUP, SDLK_LSHIFT, SDL_SCANCODE_LSHIFT, KMOD_NONE)));
        SDL_Event fromNoWindow = key(SDL_KEYUP, SDLK_a, SDL_SCANCODE_A, KMOD_NONE);
        fromNoWindow.key.windowID = 0;
        QVERIFY(!isHeldBackByMenu(fromNoWindow));

        SDL_Event mouse = sdlEvent(SDL_MOUSEBUTTONUP);
        mouse.button.button = SDL_BUTTON_LEFT;
        mouse.button.state = SDL_RELEASED;
        QVERIFY(!isHeldBackByMenu(mouse));

        SDL_Event controller = sdlEvent(SDL_CONTROLLERBUTTONUP);
        controller.cbutton.button = SDL_CONTROLLER_BUTTON_A;
        controller.cbutton.state = SDL_RELEASED;
        QVERIFY(!isHeldBackByMenu(controller));
    }

    // The buttons that closed the menu, or were held when it closed, reach the game only once let go
    // and pressed again: else the first release would send the others as new presses
    void buttonsHeldThroughMenu()
    {
        const int combo = BACK_FLAG | LB_FLAG | RB_FLAG | Y_FLAG;
        int held = combo;
        QCOMPARE(buttonsForGame(combo, held), 0);
        QCOMPARE(held, combo);

        // One let go: the others still held send nothing
        QCOMPARE(buttonsForGame(BACK_FLAG | RB_FLAG | Y_FLAG, held), 0);
        QCOMPARE(held, BACK_FLAG | RB_FLAG | Y_FLAG);

        // A new press reaches the game, beside those still held
        QCOMPARE(buttonsForGame(BACK_FLAG | RB_FLAG | Y_FLAG | A_FLAG, held), A_FLAG);

        // Let go and pressed again, while the others are still held
        QCOMPARE(buttonsForGame(BACK_FLAG | Y_FLAG | A_FLAG, held), A_FLAG);
        QCOMPARE(buttonsForGame(BACK_FLAG | RB_FLAG | Y_FLAG | A_FLAG, held), RB_FLAG | A_FLAG);
        QCOMPARE(held, BACK_FLAG | Y_FLAG);

        // All let go: everything reaches the game again
        QCOMPARE(buttonsForGame(0, held), 0);
        QCOMPARE(held, 0);
        QCOMPARE(buttonsForGame(combo, held), combo);
        QCOMPARE(held, 0);
    }
};

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    TestInput test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_input.moc"
