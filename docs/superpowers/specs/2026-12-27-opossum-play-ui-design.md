# Pheme becomes Opossum Play: new interface — design

Status: draft, waiting for the owner's approval.
Repo `vefilippo/pheme`, branch `opossum-ui` (from `publish`, 0.8.1).
Mockups: `2026-12-27-opossum-play-ui/`. The HTML files are fragments with fonts and logo served by the
mockup tool, so use the PNGs for the look and the HTML for exact text, colours and sizes.

## Intent

The owner: the interface "looks amateurish, no personality". It is Qt's stock Material theme on Moonlight's
layout, with teal, sky blue and purple mixed together. The owner's streaming product in the browser, Opossum
Play (play.opossum.tech, repo `C:/claude/opossum-play`), already has the character this app lacks. So this
app becomes Opossum Play too: one product, in the browser or as an app.

## Goals

- The same name, logo, colours, type, voice and home layout as the web version.
- Works on Windows 10/11 and on the 2011 MacBook Air (macOS 10.13), from the same QML.
- Every screen works with mouse, keyboard and controller, including the menu during a stream.
- Nobody loses paired PCs or settings.

## Non-goals

- Changes to streaming, decoding, audio, pairing or the credential file format.
- File transfer: stopped by the owner on 2026-12-27; it stays in the web version. Nothing from branch
  `files-trial` is used.
- A light theme.
- Linux as a test target. It keeps building and gets the new screens. During a stream its main thread is blocked
  (`Session::exec`), so the stream menu may not respond there, as may already be true of today's Quick Menu.
- The controller mapping screen (unfinished and hidden today).

## It fails if

- It looks right on Windows but is slow or unreadable on the 2011 Mac.
- A setting or a PC action that exists today can't be found.
- It ships half old, half new.

## Decided by the owner

1. The app becomes Opossum Play: same name, logo and icon as the web version.
2. Home: PCs in a row on top, the selected PC's games below.
3. Stream menu: one row of tiles first, "More" expands it upwards.
4. Settings: sidebar with the seven groups in the mockup.
5. "Quit game and close" closes the game and the app, and asks first (2026-12-27).
6. PC commands shows only the PC's real commands, and each one asks first (2026-12-27).
7. Build: new screens from a shared kit inside today's app, released once all are done.

## Approaches

| | Good | Cost |
|---|---|---|
| **1. New screens from a shared kit, one by one (chosen)** | Delivers the agreed designs; each screen can be tried when done | Half old, half new until the end, so one release at the end |
| 2. Repaint the current screens | Quickest, safest | No combined home, grouped Settings or expanding menu |
| 3. Second interface beside the old, with a switch | Always a way back | Every fix made twice |

Other frameworks (Tauri, Electron, Flutter, Avalonia, Slint, Dear ImGui) were set aside. The 2011 Mac stops
at macOS 10.13, which rules out or leaves unsupported most of them, and all would mean rewriting the bridge
to the existing C++ code. The app stays on Qt Quick.

## Constraints

- **Two Qt versions.** Windows is built with Qt 6.8.3, the 10.13 Mac build with Qt 5.15.2. Every QML file
  must run on both: versioned imports, no `MultiEffect`, no `QtGraphicalEffects`.
- **Software drawing on the 2011 Mac.** The owner's trial: with GPU drawing Qt text is garbled; with
  `QT_QUICK_BACKEND=software` it is readable. Nothing in the app sets this today. The 10.13 build must turn
  it on by itself when the Mac has no Metal, and leave an explicit user value alone.
- Software drawing has no shader effects, so: flat fills, `Rectangle` radius and borders, no blur, shadow,
  opacity masks or `layer.enabled`. Game covers can't be clipped to rounded corners by a mask; round them
  another way (for example when the cover is loaded) or keep them square inside a rounded frame.
- **Little animation:** only short fades or moves (0.18 s, as on the web), none that run continuously except
  a busy indicator. The UI must stay correct with animation off.
- The app forces the `basic` render loop, and during a stream SDL owns the main thread (Windows and Mac). Keep both.
- Fonts: the web version's files are WOFF2. Bundle TTF or OTF versions of the same families and weights
  (Bricolage Grotesque 600 and 800, Figtree 400, 500 and 700) with their OFL licence files. Languages those
  fonts don't cover (Japanese, Hebrew and others) must fall back to system fonts.

## Step 0: throwaway trial on the 2011 Mac

Before building anything else. A build with a few kit pieces (text in both fonts, tile, switch, segmented
choice, a cover) and the one-row and expanded menu over a real stream. The owner runs it. Questions:

1. Is text sharp and readable, and does moving the focus feel immediate, with software drawing?
2. Does the menu float over the game in full screen? The trial Files window opened full screen instead. The
   current Quick Menu uses different window flags (`Tool`, frameless, stays on top), so it may behave better.
3. Can the controller move through the menu without the game receiving the input?

Pass: text as sharp as in the system's own apps, focus follows a key press with no visible lag, the menu floats
over the game, and nothing pressed in the menu reaches the game. If any of these fails, stop and go back to the
owner before building on it. What to propose:

- 1 fails: fewer and simpler pieces on that Mac (smaller covers, no fades), then try again.
- 2 fails: draw the menu inside the stream picture, or leave full screen while the menu is open.
- 3 fails: the menu is keyboard and mouse only on that Mac.

The trial code is not kept.

## Look

Values from `C:/claude/opossum-play/web/styles/opossum.css` and the Opossum `BRAND.md`:

| Token | Value | Use |
|---|---|---|
| bg | `#1D0F1D` | Page |
| surface / surface-2 | `#2A172A` / `#3B1F3A` | Cards / selected card, tiles |
| border / border-strong | `#55354F` / `#8E7A88` | Dividers / controls |
| text / text-muted | `#FBF4E9` / `#C4B2BD` | |
| accent / on-accent | `#F2A33A` / `#1D0F1D` | Focus, main action, switch on |
| danger | `#FF8F4D` | Destructive actions and errors, always with a word |

- Cards 20 px radius, controls 12 px, buttons fully round. Headings Bricolage Grotesque, the rest Figtree.
  Digits that change (bitrate, statistics) use tabular figures where Qt allows it.
- Focus is a 3 px amber outline, the same on every control.
- QML uses the tokens by name; no colour codes outside the theme file.
- Logo and icon: the supplied files in `opossum-play/web/resources/opossum/`, never redrawn. The Windows
  `.ico` and Mac `.icns` are generated from `play-app-icon.svg`, with the small build at 48 px and below.
- The mark and amber accent were approved by the owner on 2026-12-22. They are in pull request #21 of
  `vefilippo/claude-skills`, still open; the owner merges it. It doesn't block this work.

## Screens

### Home

Replaces the separate PC and games screens (`PcView`, `AppView`).

- **Header:** logo, update notice when there is one, Help, Settings.
- **Consoles:** heading "Your consoles", "Add a console", then one card per PC, three across at the default
  window width, wrapping to more rows. States and wording follow the web version:

| State | Card says | Choosing it |
|---|---|---|
| Checking | Checking… | Selects it |
| Online | Online | Shows its games |
| Game running | Online · *game* is running | Shows its games, the running one first |
| Not paired | Not paired yet. Select it to pair. | Starts pairing: one-time password for Apollo, PIN otherwise (as today) |
| Off | No signal. I'm playing dead. | Shows a Wake button if the PC supports it, else "Turn on the PC to play." |
| Unsupported host | The PC's streaming software isn't supported | Explains |

- **Card menu** (the ⋯ button, right click, long press, or Menu on a controller) keeps every action of today:
  show all games (hidden ones included), wake, pair with PIN, pair with one-time password, check blocked ports ("Test Network"
  today), test connection (the speed test), rename, delete, details.
- **Games:** heading "On *PC*", covers as tiles with the name below. Resume is an amber button on the running
  game. The tile menu keeps: play or resume, quit game, start automatically (Direct Launch), hide.
- **At start** the PC used last is selected if it is known, else the first online one, and its games show.
- **Start automatically** (Direct Launch) acts whenever the user presses that PC's card (click, Enter or A), even
  if it is already selected, unless a game is running. Being selected by the app, or moving the focus onto the
  card, never starts a game. To see the games of another such PC without starting one, use "Show all games" in
  its card menu, which also shows hidden games as today.
- Running another game while one runs still asks before quitting the first.
- If the selected PC goes away, its card changes state and its games are replaced by the state's message; the
  screen doesn't jump. After a stream the same PC and game are selected.
- **Empty:** "No consoles yet. Add your PC to start playing.", with the waiting mascot, and a note that the app
  is looking on the network when that is on.

### Settings

The mockup `settings.html` gives the seven groups, their rows and wording: Picture, Sound and microphone, Mouse and
keyboard, Controller, Consoles and sharing, App, Advanced. Two things to take care of:

- **720p** in Resolution. It is also today's default for new installs, which stays.
- **"Use the recommended N Mbps"** beside Bitrate (not in the mockup), shown when the value differs. It turns automatic bitrate back on.

- No setting is lost and stored values and their keys don't change. Rows that today appear only on some
  systems (window mode, Discord, and so on) keep those conditions.
- A row that depends on another shows only when it applies (scale factor, microphone and level, clipboard
  options).
- "Custom" for resolution and frames opens the same entry as today. Extra resolutions and refresh rates found
  on this computer's screens stay available.
- "Test connection" tests the PC selected on the home screen, and says so. If none is selected, or it is off
  or not paired, the button is disabled with the reason.
- The 10.13 build starts with H.264 selected, for new installs only: a saved choice is never changed.
- Help text is visible under the row, not in tooltips. The app version is at the bottom of the sidebar.

### Menu during a stream

Replaces the Quick Menu. Same shortcuts (`Ctrl+Alt+Shift+\`, `Select+L1+R1+Y`).

- **One row:** Microphone, Mouse, Full screen, Stats, More, and Leave session. It always opens like this,
  bottom centre, with Microphone selected.
- **After More:** also clipboard (copy from the PC, send mine to the PC), PC commands, the list of keyboard
  shortcuts, and "Quit game and close".
- **Leave session** leaves the stream. The game keeps running on the PC, unless "Close the game when I leave" is on.
- **Quit game and close** does what "Quit" does today: it closes the game on the PC, then the app. New: it asks
  first, inside the menu, naming the game and saying unsaved progress is lost. The shortcut `Ctrl+Alt+Shift+E`
  keeps doing the same without asking.
- Tiles show the real state and update at once. If the microphone is off in Settings, its tile says "Off in
  Settings" and does nothing.
- Choosing a switch keeps the menu open. Copying, sending and PC commands close it and confirm with a message.
- PC commands lists only the commands the PC reports (set up by its owner in Apollo), by their own names. The
  section is hidden if there are none or this device isn't allowed to run them. Every command asks first, inside
  the menu, because the app can't tell from a name what it does.
- Escape, B or the shortcut goes back one level (question, then expanded, then closed).
- While it is open, keys, mouse and controller don't reach the game, and buttons held when it opened are
  released on the PC.
- On a window narrower than the menu, the tiles wrap.

**Things to repair, not only restyle.** Today, choosing Full screen, Mouse or Keyboard capture in the menu does
nothing: `QuickMenuManager::sendKeyCombo` is an empty placeholder and `toggleKeyboardCapture` was never
finished. Full screen and Mouse must work, applied on the session's own event loop as the microphone toggle
already is (`Session::requestMicrophoneMuteToggle`). When the PC reports no commands, `ServerCommandManager::refreshCommands` fills in a made-up list (restart, shut
down, sleep, hibernate, lock) and assumes permission; those do nothing on the PC, yet the app says they worked. The
made-up list goes, and the real permission is used. The message after a command says it was sent, not that it
worked, since the PC doesn't confirm it. Keyboard capture is removed from the menu;
`Ctrl+Alt+Shift+Z` stays. The controller can open the menu but can't move through it, because controller
navigation is switched off during a stream; that has to be built. The menu's position must follow the stream
window when it moves or changes size.

### Everything else

Restyled with the kit, same behaviour: starting and quitting screens, PIN and one-time password pairing, add,
rename, delete and details, speed test, credential file, start-up warnings, quit confirmation, errors,
messages over the game, and the three command-line screens. The statistics and warnings drawn into the picture
take the brand colours; their font may stay if Figtree is harder to read at that size.

## Words

- English and Italian are both written for this app, starting from the web version's `en.ts` and `it.ts`.
  Italian uses "tu". Other languages keep their translations where the text is unchanged and show English for
  new text.
- "Moonlight" and "Pheme" disappear from what users read, except credits, licence and history.
- The opossum speaks in first person only when a PC is off or a list is empty. Errors are plain: what
  happened, then what to do.
- One mascot per screen, never in an error or a list row.

## Name and upgrade

- Visible name: Opossum Play, in the window, menus, installer, shortcuts, Mac app, permission questions, README
  and help.
- **Internal names stay "Pheme"**: settings location, Mac bundle identifier, installer upgrade identity, `.pheme-cred`
  files, repository. So settings, pairings and Mac permissions carry over, and the installer replaces the
  installed Pheme instead of adding a second app. The import from Artemis stays.
- Program file: `OpossumPlay.exe` and `Opossum Play.app`. The Windows installer removes the old program and
  shortcuts. On the Mac and in portable copies the old `Pheme` program stays until the user deletes it; the
  release notes and help say so. Both use the same settings.
- The update check keeps using the same repository, so Pheme 0.8.1 users are told about it.
- The HomeLauncher project also uses the name Opossum Play as a working name. Settling that is outside this work.

## Testing

- The kit has a page showing every piece in every state, runnable alone on both Qt versions and with software
  drawing. It isn't shipped.
- Automatic checks: both builds compile; every QML file loads without warnings on both Qt versions; every
  setting shown today is still reachable, including the clipboard ones (`ClipboardManager`) and credential
  export and import; upgrade keeps settings and pairings.
- By hand, on Windows and on the 2011 Mac: each screen by mouse, by keyboard only and by controller only; 1280 x 600
  and full screen; high-DPI on Windows; English and Italian; menu in full screen, borderless and window;
  upgrade from an installed and a portable Pheme 0.8.1.
- Streaming smoothness with the menu open and closed is no worse than 0.8.1, using the statistics overlay.

## Order and release

1. Mac trial (step 0). 2. Kit. 3. Settings. 4. Home. 5. Stream menu. 6. Remaining screens. 7. Name, icon,
installers, README and help. 8. Test build for the owner on both computers, then release.

Everything stays on `opossum-ui` until step 8. Proposed version: 0.9.0.

## Left to the builder

File and component names, whether Qt's Material style stays underneath the kit, how covers are rounded, how the
home screen feeds two models, how controller input reaches the menu, exact spacing within the mockups.

## Calls made by Claude, for the owner to check

- Opening the app never starts a game; pressing a PC's card does when "start automatically" is on.
- On the Mac and in portable copies, the old Pheme is left for the user to delete.
- 720p stays the default for new installs.
- The menu always opens as one row, with Microphone selected.
- The `Ctrl+Alt+Shift+E` shortcut still quits without asking.
- Keyboard capture leaves the menu.
- H.264 is preselected on new installs of the 10.13 build.
- Other languages show English for new text.
- Internal names stay Pheme; the program file is renamed.
- Dark only. Version 0.9.0.
