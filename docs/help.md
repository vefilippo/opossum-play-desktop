# Opossum Play help

Opossum Play streams games and desktops from a PC running [Apollo](https://github.com/ClassicOldSong/Apollo) or Sunshine, and sends your microphone to that PC. Up to version 0.10.0 it was called *Pheme*: see [Coming from Pheme](#coming-from-pheme). The screens call your PCs **consoles**.

- [Setting up a host](#setting-up-a-host): add a PC and pair it
- [Coming from Pheme](#coming-from-pheme): what stays and what to delete
- [Playing](#playing): games, quitting, card menus
- [Controller and keyboard](#controller-and-keyboard)
- [During a stream](#during-a-stream): the stream menu and its shortcuts
- [Settings](#settings)
- [Troubleshooting](#troubleshooting)
- [Speed test](#speed-test)
- [Hardware decoding](#hardware-decoding)
- [Gamepad mapping](#gamepad-mapping)

## Setting up a host

1. **Install Apollo or Sunshine on the PC you want to stream from.** Apollo is needed for clipboard sharing, one-time passwords, the virtual display and the PC commands in the [stream menu](#during-a-stream). The microphone needs an [Apollo version that supports it](https://github.com/vefilippo/Apollo/releases).
2. **Find the PC in Opossum Play.** PCs on the same network appear by themselves under **Your consoles**. If yours doesn't, choose **Add a console** and enter its address or its name on the network.
3. **Pair it.** Select a card that says *Not paired yet. Select it to pair.* With Apollo, Opossum Play asks for a one-time password; with other software it shows a PIN. To choose yourself, open the card's menu (the three dots).
4. **Choose a game** below the cards and play.

### Pair with a one-time password (Apollo)

1. On the PC, open Apollo's web page, go to its PIN page and choose **OTP Pairing**. Enter a passphrase and choose **Generate PIN**.
2. In Opossum Play, enter the four-digit **PIN** that Apollo shows and the same **Passphrase**, then choose **Pair**. The PIN works for 3 minutes.

**Use a passphrase, and make it long.** Four digits alone are quickly guessed: without a passphrase, somebody on the same network could find the PIN and get between Opossum Play and your PC. From version 0.9.0, Opossum Play also checks that the PC really knows the one-time password before it trusts it.

### Pair with a PIN

1. In Opossum Play, open the card's menu and choose **Pair with a PIN**. Opossum Play shows a PIN.
2. Enter that PIN on the PC, on the web page of Apollo or Sunshine, under *PIN*. Opossum Play's message closes by itself when the PC is paired.

### Set up another device without a PIN

A credential file carries your paired PCs to another device: *Settings → Consoles and sharing → Set up another device*. See *Setting up more devices* in the [README](../README.md#setting-up-more-devices).

### Firewall and ports

If Opossum Play can't reach the host, the host's firewall or the router is probably blocking it. With the default ports, the host must accept:

| Protocol | Ports | Used for |
|----------|-------|----------|
| TCP | 47984, 47989, 48010 | Pairing, app list, starting a stream |
| UDP | 47998, 47999, 48000 | Video, control, audio |
| UDP | 48001 | Microphone (Apollo) |
| TCP and UDP | 48011 | Speed test (Apollo with Opossum Play's speed test) |

If the host uses a different base port, all of these move by the same amount. To stream from outside your home network, forward these ports on the host's router, or use a VPN such as Tailscale so the host is reachable directly.

## Coming from Pheme

Opossum Play is Pheme with a new name. It uses the same settings and pairings, so you don't have to pair again.

- **Windows, installed:** the installer replaces Pheme. If you had pinned it to the taskbar, pin Opossum Play again.
- **Windows, portable:** the old Pheme stays where it is until you delete it. To keep its settings, copy the `Pheme` folder and `portable.dat` from the old folder to the new one first.
- **Mac:** the old Pheme stays in Applications until you delete it. Both use the same settings, so deleting Pheme loses nothing. macOS may ask again for the microphone and the local network.

## Playing

Select a PC's card to see its games below. Press a game to start it. While it starts, the page shows how to open the [stream menu](#during-a-stream), except on Linux, and how to leave the game. If the stream can't start or ends by itself, a message says why; **Help** in it opens [Troubleshooting](#troubleshooting).

- **A game that is running says Resume.** Leaving the stream doesn't quit the game: press it to go back. To have it quit every time, turn on *Settings → Consoles and sharing → Close the game when I leave*.
- **Quit a game** with the **Quit** button above the games, or **Quit game** in the game's menu. Opossum Play asks first: unsaved progress is lost. If you press another game while one runs, it asks whether to quit the first one.
- **A PC that is off** says *No signal. I'm playing dead.* **Wake** turns it on, if the PC allows being woken over the network. The button is there only when Opossum Play knows how to wake that PC.

**The menu of a PC** (three dots on its card) holds what fits its state:

| Entry | What it does |
|-------|--------------|
| **Show all games** | Shows hidden games too |
| **Wake** | Turns on a PC that is off |
| **Pair with a PIN**, **Pair with a one-time password** | For a PC that isn't paired |
| **Test connection** | Opens the [speed test](#speed-test) |
| **Check blocked ports** | Checks whether the network this device is on blocks streaming |
| **Rename**, **Details** | Changes the PC's name in Opossum Play; shows its state, its addresses and what it lets this device do |
| **Remove** | Takes the PC off the list. To play on it again, you have to pair it again |

**The menu of a game:** **Play** or **Resume**, **Quit game** while it runs, and:

- **Start automatically**: selecting the PC's card starts this game at once.
- **Hide**: takes the game off the list. To get it back, choose **Show all games** in the PC's menu and turn **Hide** off in the game's menu.

## Controller and keyboard

You can use all of the home screen and Settings without a mouse.

| To | Controller | Keyboard |
|----|------------|----------|
| Move | D-pad or left stick | Arrow keys |
| Select | A | Enter |
| Open the menu of a card or game | X | Menu key |
| Go back; on the home screen, quit Opossum Play | B | Esc |
| Open Settings | Y or Start | Menu key, where nothing has a menu of its own |
| Remove the selected PC | | Delete |
| Go to the first or last game | | Home, End |
| Add a console | | Ctrl + N (Mac: Cmd + N) |
| Open this page | | F1 (Windows) |

With a mouse, right-click a card or game to open its menu; on a touchscreen, hold it. If A and B are the wrong way round on your controller, turn on *Settings → Controller → Swap A/B and X/Y*. For the controller and the keyboard during a stream, see [During a stream](#during-a-stream).

## During a stream

The stream menu opens over the game, which keeps running. While it is open, your keys, buttons and clicks stay in the menu.

| To | Controller | Keyboard |
|----|------------|----------|
| Open the menu | `Select + L1 + R1 + Y` | `Ctrl + Alt + Shift + \` (Mac: `Control + Option + Shift + \`) |
| Move | D-pad | Arrow keys |
| Choose | A | Enter or Space |
| Go back one step, then close the menu | B, or the opening buttons again | Esc, or the opening keys again |

You can also click or touch what you want.

The menu opens as one row, with **Leave session** above it. Leaving doesn't quit the game, unless **Close the game when I leave** is on in Settings.

| Tile | What it does |
|------|--------------|
| **Microphone** | Mutes and unmutes your microphone. It also says if the microphone is off in Settings, or if the PC didn't accept it |
| **Mouse** | Changes between *For games* and *For the desktop* |
| **Full screen** | Turns full screen on and off |
| **Stats** | Shows or hides the performance stats |
| **More** | Makes the menu taller, with what follows. **Less** goes back to one row |

After **More**:

- **Quit game and close** quits the game on the PC and closes Opossum Play. It asks first: unsaved progress is lost.
- **Copy from the PC** puts the PC's clipboard text on this device. **Send mine to the PC** puts yours on the PC's clipboard. Both need *Share the clipboard* on in Settings and the PC's permission; the menu says which is missing.
- **PC commands** are the ones set up in Apollo on that PC; choose one and confirm. The list is there only if the PC has commands and allows this device to use them. Opossum Play shows that a command was sent; the PC doesn't say what came of it.
- **Shortcuts during the game** lists the keys below. They work over the game, not while the menu is open.

The menu says *Ctrl+Alt+Shift+* and these keys; on a Mac it is *Control+Option+Shift+*.

| Key, after `Ctrl + Alt + Shift` | Action |
|-----|--------|
| `K` | Mute or unmute the microphone |
| `V` | Type your clipboard text on the PC |
| `Z` | Give the mouse and keyboard to the PC, or take them back |
| `Q` | Leave the session |
| `E` | Quit the game and close Opossum Play |

The other shortcuts are in the [README](../README.md#shortcuts).

**On Linux** the menu isn't available: Opossum Play says so over the stream. The keyboard shortcuts work.

## Settings

Choose **Settings** at the top right of the home screen. Changes save by themselves.

| Page | What is in it |
|------|---------------|
| **Picture** | Resolution, frames per second, bitrate with **Test connection**, window, HDR, V-Sync, frame pacing, virtual display, resolution scaling |
| **Sound and microphone** | Speakers, muting, microphone and its level |
| **Mouse and keyboard** | Mouse for games or for the desktop, shortcuts like Alt+Tab, buttons, scrolling, touchscreen |
| **Controller** | Swapped buttons, mouse with a held Start, use in the background |
| **Consoles and sharing** | Finding PCs, quitting games, network warnings, clipboard, credential file |
| **App** | Language, how the app opens, keeping the screen awake, warnings, stats |
| **Advanced** | Video decoder, video codec, renderer, full colour, very high bitrates |

English and Italian are complete. In other languages some texts are still in English.

## Troubleshooting

- **"Connection terminated" or the host disappears mid-stream.** Check that the host app (Apollo or Sunshine) is still running on the host; restarting its service drops every stream.
- **Stream stutters, or the picture freezes and goes blocky.** That is lost network packets. Lower **Bitrate** in *Settings → Picture*, or let the [speed test](#speed-test) recommend one; use a wired connection, or move closer to the Wi-Fi access point. On a virtual machine, check its virtual network adapter.
- **"No video received from host."** UDP 47998 is blocked: see [Firewall and ports](#firewall-and-ports).
- **The host doesn't hear the microphone.** Check that **Send my microphone** is on in *Settings → Sound and microphone* and that the bar under **Level** moves when you speak. The host needs an Apollo version that supports the microphone, and that UDP 48001 is open. `Ctrl + Alt + Shift + K` mutes and unmutes the microphone; while muted, a notice is shown during the stream.
- **The host doesn't appear, or says it is off.** Check that it is on and that Apollo or Sunshine is running. **Check blocked ports** in its card's menu tells you if your network blocks streaming. *Settings → Consoles and sharing → Find PCs on this network* must be on for Opossum Play to find PCs by itself.
- **The host says "Not paired yet" although you paired it.** It no longer knows this device. Pair it again.
- **A one-time password isn't accepted.** Get a new one from Apollo: it works once and for 3 minutes. Enter the passphrase exactly as you typed it there.
- **Opossum Play crashed.** Opossum Play writes a log (`OpossumPlay-*.log`) and, after a crash, a dump (`OpossumPlay-*.dmp`). The portable version keeps them next to `OpossumPlay.exe`. Attach both when you report the problem.

## Speed test

If a stream stutters or drops frames, check how much of it gets from the host to you: open the menu on the PC's card and choose **Test connection**, then **Start**. For the PC selected on the home screen, there is the same button in *Settings → Picture*, next to **Bitrate**.

The host sends test traffic the way it sends video (UDP, from the host to you) at 5, 10, 20, 40 and 80 Mbps, about 4 seconds each, and stops at the first speed that loses more than 5%. For each speed you see what arrived, how much was lost and the jitter; a speed that loses more than 1% says *too much lost*. Then come the round-trip time and a **recommended bitrate**. **Use N Mbps** sets it as your video bitrate.

- Losses at every speed usually mean a weak connection on your side (Wi-Fi far from the router, a phone hotspot), or a long route to the host. A round trip above ~150 ms is distance, and no setting changes it.
- Don't run it while streaming: both compete for the same connection.

It needs a host running [vefilippo/Apollo](https://github.com/vefilippo/Apollo/releases) v0.4.6-mic.7 or later, and a paired device with the **View** permission in Apollo's web page. Apollo answers on its base port + 22 (48011 by default), TCP and UDP; with UPnP on it opens that port on the router by itself, otherwise forward it with the other ports. Speed test can be turned off in Apollo's *Configuration → Network*.

## Hardware decoding

Opossum Play decodes video on the GPU. If it says *No hardware decoding* at start, streaming falls back to the CPU and may stutter or lag.

1. **Update the GPU driver** from Intel, AMD or NVIDIA (not only through Windows Update). This fixes most cases.
2. **Try another codec.** In *Settings → Advanced*, set **Video codec** to H.264, which every GPU decodes. HEVC and AV1 need newer GPUs.
3. **Leave Video decoder on Automatic** in *Settings → Advanced*. *Hardware* only stops the stream from starting when the GPU can't decode the codec.
4. **On a virtual machine or remote desktop,** the GPU often isn't available to Opossum Play. Use a GPU passed through to the VM, or set **Video decoder** to *Software* with a low resolution.
5. **On Linux under XWayland,** hardware decoding doesn't work: start Opossum Play with `QT_QPA_PLATFORM=wayland`, or use an X11 session.

## Gamepad mapping

Opossum Play recognises most gamepads by itself: it ships a list of known controllers and downloads updates to it at start. If it says *Controller not recognised* at start, or that a gamepad has no mapping, add one yourself:

1. Create a mapping for your gamepad with a tool such as *SDL2 Gamepad Tool*. A mapping is one line that starts with the gamepad's GUID, for example `03000000...,My Gamepad,a:b0,b:b1,...`.
2. Set the environment variable `SDL_GAMECONTROLLERCONFIG` to that line (several mappings go on separate lines), then start Opossum Play.

Opossum Play saves the mapping, so you only need the variable once. If your gamepad is missing from the known list, consider adding it to [SDL_GameControllerDB](https://github.com/gabomdq/SDL_GameControllerDB) so it works for everyone.
