# Opossum Play: Mac Trial Implementation Plan (step 0)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A throwaway build the owner runs on the 2011 MacBook Air, to learn whether the new look and the new stream menu work there before the real screens are built.

**Architecture:** A page of sample pieces opens from the main window. A new menu window (`TrialMenuWindow`) replaces the Quick Menu's window during a stream and also runs in a small test program on Windows. On Macs without Metal the app switches Qt to software drawing by itself.

**Tech Stack:** C++17, Qt Quick (Qt 5.15.2 on the Mac, 6.8.3 on Windows), SDL2, qmake, Qt Test, GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-12-27-opossum-play-ui-design.md`, section "Step 0"

**Covers only step 0.** Its result can change the design, so steps 1 to 8 (kit, Settings, home, menu, remaining screens, name, release) get their own plans once the result is known.

## Global Constraints

- Work on branch `opossum-ui-trial`, made from `opossum-ui`. Never merged. The fonts may be copied to `opossum-ui` later.
- Every QML file runs on Qt 5.15.2 and 6.8.3: versioned imports, no `MultiEffect`, no `QtGraphicalEffects`.
- Flat fills only: no blur, shadow, opacity mask, `layer.enabled`; no fades in this trial.
- Colours: bg `#1D0F1D`, surface `#2A172A`, surface-2 `#3B1F3A`, border `#55354F`, border-strong `#8E7A88`, text `#FBF4E9`, text-muted `#C4B2BD`, accent `#F2A33A`, on-accent `#1D0F1D`. Focus is a 3 px accent outline.
- Fonts: Bricolage Grotesque 600 and 800, Figtree 400, 500 and 700, as TTF, with their OFL files.
- An explicit `QT_QUICK_BACKEND` set by the user is left alone. The `basic` render loop stays.
- Settings, pairings and the app's name are not touched.
- Trial log lines start with `OP-TRIAL`. They never contain host names, addresses, typed text or clipboard contents.

## Review Focus

- The button that closes the menu must not reach the game: close on release, not on press (Task 2, `closesOnRelease`).
- Expanding near the bottom of the screen must grow upwards and stay inside the stream (Task 2, `expandsUpwards`).
- A stream window smaller than the menu: tiles wrap and the menu is no wider than the stream (Task 2, `narrowStream`).
- Buttons still held after the opening shortcut must not stay pressed in the game after closing (Task 3, step 5).
- Opening and closing many times in one stream keeps working and leaves the stream focused (Task 2, `reopens`; Task 4 checklist).

---

### Task 1: Fonts, sample page and software drawing

**Files:**
- Create: `app/res/fonts/` with `Figtree-{Regular,Medium,Bold}.ttf`, `BricolageGrotesque-{SemiBold,ExtraBold}.ttf`, `OFL-Figtree.txt`, `OFL-BricolageGrotesque.txt`
- Create: `app/trial/trialfonts.h`, `app/trial/trialfonts.cpp`, `app/trial/TrialKit.qml`
- Create: `app/trial/macgraphics.h`, `app/trial/macgraphics.mm` (macOS only)
- Create: `tests/optrial/optrial.pro`, `tests/optrial/tst_optrial.cpp`, `tests/optrial/run-tests.bat`
- Modify: `app/app.pro`, `app/qml.qrc`, `app/resources.qrc`, `app/main.cpp`, `app/gui/main.qml`

**Interfaces:**
- Produces: `bool loadTrialFonts();` true when all five load. Families are exactly `"Figtree"` and `"Bricolage Grotesque"`.
- Produces (macOS): `bool macHasMetal();` and `void macFloatOverFullScreen(QWindow* window);`

- [ ] **Step 1: Make the font files.** In the scratchpad, with a Python virtual environment holding `fonttools`: download `Figtree[wght].ttf` and `BricolageGrotesque[opsz,wdth,wght].ttf` and their `OFL.txt` from `github.com/google/fonts` (`ofl/figtree`, `ofl/bricolagegrotesque`), then `fontTools.varLib.instancer` with `updateFontNames=True` at `wght` 400/500/700, and `opsz=14, wdth=100, wght` 600/800. Copy only the results into the repo.
- [ ] **Step 2: Write the failing test** in `tst_optrial.cpp`. Copy the build script's shape from `tests/speedtest/run-tests.bat`; link SDL2 and Qt `gui quick quickcontrols2 qml testlib`.

```cpp
void fontsLoad() {
    QVERIFY(loadTrialFonts());
    for (int w : {QFont::Normal, QFont::Medium, QFont::Bold})
        { QFont f("Figtree"); f.setWeight(QFont::Weight(w)); QCOMPARE(QFontInfo(f).family(), QString("Figtree")); }
    for (int w : {QFont::DemiBold, QFont::ExtraBold})
        { QFont f("Bricolage Grotesque"); f.setWeight(QFont::Weight(w)); QCOMPARE(QFontInfo(f).family(), QString("Bricolage Grotesque")); }
}
void kitLoads() {
    QQuickView v; QSignalSpy warnings(v.engine(), &QQmlEngine::warnings);
    v.setSource(QUrl("qrc:/trial/TrialKit.qml"));
    QCOMPARE(v.status(), QQuickView::Ready); QCOMPARE(warnings.count(), 0);
}
```

- [ ] **Step 3: Run it.** `tests\optrial\run-tests.bat`. Expected: does not build, `loadTrialFonts` is missing.
- [ ] **Step 4: Implement** `loadTrialFonts()` with `QFontDatabase::addApplicationFont`, and `TrialKit.qml`: a heading in each Bricolage weight; a paragraph in each Figtree weight at 14 and 16 px, including `Perché no? Già · 0123456789`; three tiles, a switch, a three-way choice, an amber button and an outline button that take keyboard focus and respond; six covers, 3:4, from `res/no_app_image.png`, in a grid that scrolls; and the text "Drawing: software" or "Drawing: GPU" from `GraphicsInfo.api`.
- [ ] **Step 5: Run it again, twice:** plain, and with `QT_QUICK_BACKEND=software`. Expected: PASS both times. Save a screenshot of the page in each mode and look at both.
- [ ] **Step 6: Connect it to the app.** In `main.cpp`, load the fonts after `QGuiApplication` exists. Before it exists, on macOS with Qt 5 only: if `QT_QUICK_BACKEND` is unset and `macHasMetal()` is false, set it to `software` and log `OP-TRIAL software drawing on`. `macHasMetal()` tests `MTLCreateSystemDefaultDevice()`. In `main.qml`, add a toolbar button "Trial" that opens the page.
- [ ] **Step 7: Build the app on Windows** with `scripts\build-artemis-arch.bat Release` from a Qt 6.8.3 prompt. Expected: `Pheme.exe` is built; the Trial button opens the page.
- [ ] **Step 8: Commit** `trial: Opossum fonts, sample page, software drawing without Metal`

### Task 2: The menu window

**Files:**
- Create: `app/trial/trialmenuwindow.h`, `app/trial/trialmenuwindow.cpp`, `app/trial/TrialMenu.qml`
- Modify: `app/app.pro`, `app/qml.qrc`, `tests/optrial/optrial.pro`, `tests/optrial/tst_optrial.cpp`

**Interfaces:**
- Consumes: `macFloatOverFullScreen(QWindow*)`
- Produces:

```cpp
class TrialMenuWindow : public QObject {
    Q_OBJECT
public:
    explicit TrialMenuWindow(QObject* parent = nullptr);
    void open(const QRect& stream);            // one row, Microphone focused
    void close();
    bool isOpen() const;
    void setStreamRect(const QRect& stream);   // follows the stream window
    void handleControllerButton(const SDL_ControllerButtonEvent& event);
    QQuickView* view() const;
    qint64 worstFocusMs() const;               // key press to next drawn frame
signals:
    void actionChosen(const QString& action);
    void closed();
};
```

- `TrialMenu.qml` root: `property bool expanded`, `property string focusedItem`, `signal actionChosen(string action)`. Item and action names: `microphone`, `mouse`, `fullscreen`, `stats`, `more`, `leave`; expanded adds `clipboard_fetch`, `clipboard_upload`. Text and layout from `stream-menu.png` and `stream-menu-v2.html` in the spec's mockup folder. "Quit game and close" and the shortcut list are drawn; PC commands and quitting do nothing in this trial.

- [ ] **Step 1: Write the failing tests.** `stream` is `QRect(100, 100, 1280, 720)` unless given. `press(button)` sends a down then an up event.

```cpp
void opensAtBottomCentre()  // view width 900; centre x == stream centre x (±1); bottom == stream bottom - 24 (±1); focusedItem "microphone"
void movesWithController()  // DPAD_RIGHT x2 -> "fullscreen"; DPAD_LEFT -> "mouse"
void movesWithKeyboard()    // QTest::keyClick Right x4 -> "more"
void expandsUpwards()       // choose "more": expanded true, bottom edge unchanged, top edge higher and >= stream top
void backGoesOneLevel()     // expanded, B -> one row, still open; B -> closed, one closed() signal
void closesOnRelease()      // B down: still open; B up: closed
void choosesAction()        // A on "stats": actionChosen("stats") once, still open
void narrowStream()         // QRect(0,0,640,480): view width <= 640, height <= 480, every tile inside the view
void followsStream()        // setStreamRect moved by (50,30): view moves by (50,30)
void reopens()              // open/close 20 times: always one row, "microphone" focused, visible after open
```

- [ ] **Step 2: Run them.** Expected: does not build, `TrialMenuWindow` is missing.
- [ ] **Step 3: Implement.** A `QQuickView` with `Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint`, transparent colour, `SizeViewToRootObject`; reposition from the bottom edge whenever the root's height changes. Controller buttons become Qt key events sent straight to the view, with the mapping in `SdlGamepadKeyNavigation::onPollingTimerFired` (arrows, A = Return, B = Escape). Time from each key press to the next `frameSwapped`; log `OP-TRIAL menu open`, `closed`, and `worst focus ms` on close. On macOS call `macFloatOverFullScreen` after the window is created: `collectionBehavior` gains `FullScreenAuxiliary`, and `hidesOnDeactivate` is off.
- [ ] **Step 4: Run them** plain and with `QT_QUICK_BACKEND=software`. Expected: PASS both times.
- [ ] **Step 5: Commit** `trial: stream menu window with controller and keyboard`

### Task 3: The menu over a real stream

**Files:**
- Modify: `app/backend/quickmenumanager.h`, `app/backend/quickmenumanager.cpp`, `app/streaming/session.h`, `app/streaming/session.cpp` (events near 2355 and 2560-2583, geometry near 2174), `app/streaming/input/gamepad.cpp` (`sendGamepadState`)

**Interfaces:**
- Consumes: `TrialMenuWindow`
- Produces: `bool Session::isMenuOpen() const;` and `bool QuickMenuManager::isMenuOpen() const;`

- [ ] **Step 1: Show the new window.** `QuickMenuManager::setVisible` opens and closes a `TrialMenuWindow` with the stream's rectangle; `closed()` keeps `isVisible` right. On `SDL_WINDOWEVENT_MOVED` and `SIZE_CHANGED` the session updates the rectangle. Windows display scaling isn't handled here; test at 100 %.
- [ ] **Step 2: Connect the actions that already work:** `microphone` → `requestMicrophoneMuteToggle`, `stats` → `toggleStats`, `leave` → `disconnect`, clipboard → `fetchClipboard` / `uploadClipboard`.
- [ ] **Step 3: Make full screen and mouse work.** Add `SDL_CODE_MENU_FULLSCREEN 107` and `SDL_CODE_MENU_MOUSE_MODE 108` beside `SDL_CODE_TOGGLE_MICROPHONE_MUTE`; the menu pushes them and the session's loop runs the same code as the shortcuts (`performSpecialKeyCombo` with `KeyComboToggleFullScreen` / `KeyComboToggleMouseMode`, made callable from `Session`).
- [ ] **Step 4: Keep input away from the game.** While the menu is open, the session's loop: gives controller buttons to both the input handler and `handleControllerButton`; drops key-down, mouse-button-down, motion, wheel and controller sensor and touchpad events; still passes key-up and mouse-button-up, so nothing stays pressed. `sendGamepadState` returns without sending while the menu is open, but the handler keeps tracking which buttons are held, so the opening shortcut can also close it.
- [ ] **Step 5: Check on Windows** against a real Apollo host with a controller tester page open on it. Expected: moving in the menu shows nothing on the tester; after opening with `Select+L1+R1+Y`, letting go and closing with B, no button shows as held; full screen, mouse, microphone and stats each change; leaving works. If no controller is available, say so and leave this check to the owner.
- [ ] **Step 6: Run `tests\optrial\run-tests.bat` again.** Expected: PASS.
- [ ] **Step 7: Commit** `trial: new menu over the stream, input kept from the game`

### Task 4: Mac build and the owner's check

**Files:**
- Create: `docs/superpowers/plans/2026-12-27-opossum-play-mac-trial-result.md` (on `opossum-ui`, not the trial branch)

- [ ] **Step 1: Ask the owner before pushing.** The repository is public; the branch shows the planned look. Push `opossum-ui-trial` only after a yes.
- [ ] **Step 2: Build.** `gh workflow run macos-legacy.yml --ref opossum-ui-trial`. Expected: success and one DMG artifact, including the check that every binary targets macOS 10.13. Recent runs took 18 to 28 minutes.
- [ ] **Step 3: Give the owner the DMG and this checklist.**
  1. Open the app and press Trial. Does it say "Drawing: software"? Is all text sharp? Take a screenshot.
  2. Move with the arrow keys and scroll the covers. Is there a visible delay?
  3. Stream in full screen and press `Ctrl+Alt+Shift+\`. Does the menu float over the game, with the game still visible? Take a photo if not.
  4. Move, press More, go back with Escape. Open and close it ten times. Does the game get the keyboard back each time?
  5. The same in Borderless and Window modes.
  6. With a controller, if you have one: `Select+L1+R1+Y`, move, close with B. Does anything move in the game?
  7. Try Full screen, Mouse, Microphone, Stats and Leave session in the menu.
  8. Does the stream stutter while the menu is open?
  9. Send the newest `Pheme-*.log`.
- [ ] **Step 4: Record the result** for each of the spec's three questions: pass or fail, the owner's words, and `worst focus ms` from the log. Aim for 100 ms or less; the owner's impression decides.
- [ ] **Step 5: Decide.** All pass: write the plan for the kit and Settings. Any failure: stop, and bring the owner the matching option from the spec's step 0. Update the spec with what was learned and commit it to `opossum-ui`.
