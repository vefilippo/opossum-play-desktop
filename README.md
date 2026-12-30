# Opossum Play

Opossum Play is a desktop client for game streaming from [Apollo](https://github.com/ClassicOldSong/Apollo) and [Sunshine](https://github.com/LizardByte/Sunshine) hosts that **sends your microphone to the host**. You can use voice chat in games and talk on calls on the streaming PC while you play from another room.

Opossum Play started as a fork of **[Artemis Qt](https://github.com/wjbeckett/artemis) 0.6.7** (August 2025), the desktop client for Apollo, itself built on Moonlight Qt. Everything Artemis Qt does, Opossum Play does too; it adds microphone streaming. See [Where Opossum Play comes from](#where-opossum-play-comes-from).

> **Name:** Up to version 0.10.0 this app was called *Pheme*. The settings folder and the `.pheme-cred` files keep that name, so settings and pairings carry over.

## What Opossum Play adds

- **A new home screen and new Settings** (0.9.0). Your PCs and their games are on one page, and mouse, keyboard and controller all work on it. They are complete in English and Italian; in other languages some texts are still in English. The [help page](docs/help.md) explains them.
- **A stream menu.** `Ctrl + Alt + Shift + \` or `Select + L1 + R1 + Y` opens it over the game: microphone, mouse, full screen, stats, clipboard, PC commands, leave or quit. See [During a stream](docs/help.md#during-a-stream). Not available on Linux yet.
- **Microphone streaming.** Your mic is captured with SDL, encoded as Opus (48 kHz mono, 20 ms frames, with in-band FEC) and sent to the host over its own stream.
- **Encrypted mic packets.** Mic audio is encrypted with AES-GCM. This is a local protocol extension (`SS_ENC_MICROPHONE_GCM`, `0x10`), implemented in [vefilippo/moonlight-common-c](https://github.com/vefilippo/moonlight-common-c).
- **Device picker and level meter.** In *Settings → Sound and microphone* you can choose the input device and see a live level meter, so you can check the mic works before you connect.
- **Mute during a stream.** Press `Ctrl + Alt + Shift + K` or use the stream menu. While muted, Opossum Play sends silence instead of stopping, so the host's audio playback stays continuous and unmuting is instant.
- **Builds for older Macs.** A separate build runs on Intel Macs with macOS 10.13 High Sierra or later, such as a 2011 MacBook Air.
- **Speed test.** **Test connection** in a PC's menu, or in *Settings → Picture*, measures how much of a stream gets from the host to you (loss, jitter, round trip) at 5 to 80 Mbps and recommends a bitrate. Needs [vefilippo/Apollo](https://github.com/vefilippo/Apollo/releases) v0.4.6-mic.7 or later.
- **Credential file.** Pair one device, export a passphrase-protected file, and import it on your other devices: they connect to your hosts without a PIN. See [Setting up more devices](#setting-up-more-devices).

The host must accept the microphone stream. Use [vefilippo/Apollo](https://github.com/vefilippo/Apollo), an Apollo build with mic passthrough. A standard Apollo or Sunshine host still works for video and audio, and simply ignores the mic.

From Artemis Qt and Moonlight Qt, Opossum Play keeps: hardware decoding (H.264, HEVC, AV1), HDR, up to 7.1 surround, clipboard sync, PC commands (set up in Apollo on the PC), pairing with a one-time password, fractional refresh rates, resolution scaling, virtual display control and gamepad support.

## Download

Get the latest version from the [Releases](https://github.com/vefilippo/opossum-play-desktop/releases) page.

| Platform | File | Notes |
|----------|------|-------|
| Windows 10/11 x64 | `…-windows-x64-portable.zip` | Unzip and run `OpossumPlay.exe`; the Visual C++ runtime is included |
| Windows 10/11 x64 | `…-windows-setup.exe` | Installer |
| macOS 10.13+ (Intel) | `…-macOS-10.13-x86_64.dmg` | For older Macs; see below |

**Coming from Pheme?** Opossum Play uses the same settings and pairings. The installer replaces the installed Pheme; pin the app to the taskbar again if you had pinned it. On a Mac, or with the portable version, the old Pheme stays until you delete it. Copy the `Pheme` folder and `portable.dat` from the old portable folder to the new one to keep its settings. macOS may ask again for the microphone and the local network.

**Coming from Artemis?** The first time Opossum Play starts, it imports your Artemis settings and paired hosts, so you don't need to pair again. Opossum Play installs alongside Artemis rather than replacing it.

### macOS

The macOS builds are unsigned. The first time you open the app, right-click it and choose **Open**. If macOS says the app "is damaged", run:

```bash
xattr -cr "/Applications/Opossum Play.app"
```

macOS 10.14 and later ask for microphone permission the first time a stream starts with the mic enabled.

**macOS 10.13 build:** built with Qt 5.15 and dependencies compiled for 10.13, for Intel Macs whose last supported macOS is High Sierra. On these Macs, choose **H.264** in *Settings → Advanced → Video codec*: they have no hardware decoder for HEVC. Automated checks confirm every binary targets 10.13, and the build has been tried on a 2011 MacBook Air.

## Setting up more devices

Pair one device with your host as usual. Then, in *Settings → Consoles and sharing → Set up another device*:

1. Choose **Export…**, pick where to save the file and set a passphrase of at least 8 characters.
2. On the other device, choose **Import…** in the same place, select the file and enter the passphrase.
3. Choose **Quit now** and start Opossum Play again. Your hosts appear as paired.

The file holds this device's identity and every paired host, with all its addresses. Keep it private: together with its passphrase it gives full access to your PCs, and all devices that import it share one identity, so the host sees them as one client. Nothing changes on the host.

Importing replaces the device's own identity, so hosts it had paired on its own need pairing again. If the device already knows a host, the import updates only that host's certificate, not its addresses.

## Shortcuts

All keyboard shortcuts use the `Ctrl + Alt + Shift` prefix (Mac: `Control + Option + Shift`).

| Key | Action |
|-----|--------|
| `\` | Open the stream menu; in it, go back or close |
| `K` | Mute/unmute the microphone |
| `Q` | Leave the session |
| `E` | Quit the game and close Opossum Play |
| `S` | Toggle performance stats |
| `X` | Toggle fullscreen |
| `M` | Toggle mouse capture mode |
| `Z` | Give the mouse and keyboard to the PC, or take them back |
| `C` | Toggle cursor visibility |
| `V` | Type your clipboard text on the PC |
| `L` | Toggle pointer region lock |
| `D` | Minimize window |

| Gamepad | Action |
|---------|--------|
| `Select + L1 + R1 + Y` | Open the stream menu; in it, go back or close |
| `Start + Select + L1 + R1` | Leave the session |
| `Select + L1 + R1 + X` | Toggle performance stats |
| Long press `Start` | Toggle mouse emulation |

## Building

```bash
git clone --recursive https://github.com/vefilippo/opossum-play-desktop.git
cd opossum-play-desktop
```

The streaming library comes from the `moonlight-common-c` submodule ([vefilippo/moonlight-common-c](https://github.com/vefilippo/moonlight-common-c)). Clone with `--recursive`, or run `git submodule update --init --recursive`.

**Requirements:** Qt 6.7+ (6.8 recommended), FFmpeg, SDL2 and SDL2_ttf, OpenSSL, Opus.

**Windows:** Open a Qt command prompt in the repo root and run `scripts\build-artemis-arch.bat Release`, or `scripts\package-windows.bat` for the portable zip and the x64 installer (this also needs a .NET SDK). The architecture (x64 or arm64) comes from the Qt kit on your `PATH`. This works with the standalone Visual Studio 2022 Build Tools; a full Visual Studio install isn't needed. The portable zip includes the VC++ runtime.

**macOS (current):** Requires Xcode 14+ and `brew install qt6 ffmpeg opus sdl2 sdl2_ttf create-dmg`. Build with `qmake6 artemis.pro CONFIG+=release && make -j$(sysctl -n hw.ncpu)`, then run `scripts/generate-dmg.sh Release`.

**macOS 10.13 (legacy Intel):** On an Intel Mac with Xcode, run `scripts/macos-legacy/build-deps.sh <prefix>` to compile the dependencies for 10.13, then `scripts/macos-legacy/build-app.sh <prefix> <Qt 5.15 clang_64 dir> <version>`. The `macos-legacy.yml` workflow does the same on GitHub Actions.

**Linux:** Install the Qt 6, SDL2, FFmpeg, Opus, OpenSSL, VA-API/VDPAU and libdrm development packages, then run `qmake6 artemis.pro CONFIG+=release && make -j$(nproc)`.

The project files keep their Artemis names (`artemis.pro`, `build-artemis-arch.bat`), so changes from Artemis Qt can still be merged easily.

## Where Opossum Play comes from

Opossum Play is the latest step in a chain of open-source projects:

1. **[Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt)** by the [Moonlight Team](https://github.com/moonlight-stream) provides the core: the GameStream protocol, decoding, rendering and input.
2. **[Artemis Android](https://github.com/ClassicOldSong/moonlight-android)** by [ClassicOldSong](https://github.com/ClassicOldSong), the author of the Apollo host, added Apollo-specific features: clipboard sync, server commands, OTP pairing, virtual displays and UUID app launching.
3. **[Artemis Qt](https://github.com/wjbeckett/artemis)** by [wjbeckett](https://github.com/wjbeckett) brought those features to desktop and added an in-stream menu (since replaced by Opossum Play's own), fractional refresh rates, resolution scaling and multi-platform CI. **Opossum Play was forked from Artemis Qt 0.6.7**, the `develop` branch at commit `afe2de7f` (31 August 2025).
4. **[moonlight-qt-mic](https://github.com/logabell/moonlight-qt-mic)** by [logabell](https://github.com/logabell) supplied the original microphone capture, which was ported onto Artemis Qt.
5. **Opossum Play** (this repo; first published as `vefilippo/artemis`) adds AES-GCM mic encryption, device selection, the level meter, mute, the macOS 10.13 build and Windows packaging fixes. It was renamed Pheme for version 0.7.0 and Opossum Play after 0.10.0.

Thanks also to [LizardByte](https://github.com/LizardByte) for Sunshine.

Opossum Play is an independent fork and isn't affiliated with or supported by the projects above. Please report Opossum Play problems [here](https://github.com/vefilippo/opossum-play-desktop/issues), not to them.

## License

GPL v3. See [LICENSE](LICENSE).
