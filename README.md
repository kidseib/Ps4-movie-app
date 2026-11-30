# Orbis Cinema

Orbis Cinema is an experimental PS4 homebrew launcher for movie websites. Its controller-friendly menu opens **CNO Beta**, **Fli**, **CNO Classic**, or the **FMHY video directory** in the console's system browser dialog. CNO Beta is selected at startup.

![Orbis Cinema launcher artwork showing CNO Beta, Fli, Direct Video, CNO Classic, and FMHY](docs/launcher.png)

## Install the beta

[**Download the beta**](../../releases)

1. Open the newest beta and download the PS4 package under **Downloads**.
2. Copy it to the root of an exFAT or FAT32 USB drive.
3. On a PS4 already set up to run homebrew, install it with your homebrew package installer.
4. Launch **Orbis Cinema** from the home screen. Use D-pad left or right to select a source, **Cross** to open it, and **Circle** to exit the launcher. Close the browser dialog to return to the source menu.

This package passed OpenOrbis validation. Launch, controller input and playback on a physical PS4 still need testing. Site JavaScript, video playback, seeking and fullscreen depend on the firmware and each site's player.

## Direct Video

Choose **Direct Video**, select the URL field, and enter a direct HTTP or HTTPS media URL, such as an H.264/AAC MP4 on a media server you can access. Select **Open video**. The playback buttons offer pause, 10-second skips, and fullscreen when the system browser supports it.

This screen uses the PS4's HTML5 video element without the streaming sites' catalog and embedded-player scripts. It does not extract streams from CNO, Fli, or other watch pages. Site playback is separate and may still lag.

## What to test

- Launch the app from the home screen and switch between the source cards.
- Open CNO Beta and try starting a video, seeking and entering fullscreen.
- Close the browser, confirm the source menu returns, and repeat with Fli. If CNO Beta fails to render, try CNO Classic.
- Open Direct Video with a known-good MP4 and check startup, pause, seeking, fullscreen, and return to the menu.
- If a step fails, report the PS4 model, firmware, beta version, source, and the first step that failed in [GitHub Issues](../../issues).

## How it's built

| File | What it does |
| --- | --- |
| `main.c` | Reads DualShock 4 input, draws the source menu through VideoOut, and opens the chosen URL in the PS4 browser dialog. |
| `browser.h` | Declares the browser dialog parameters and verifies their layout at compile time. |
| `player_server.c` and `player.html` | Serve the standalone media page on loopback while Direct Video is open. The browser fetches the media directly from its source. |
| `art.py` | Generates the 720p menu frames and home-screen icon with Pillow. The image above comes from this generator. |
| `build.sh` | Compiles the C application with Clang and LLD, builds the PS4 executable, writes package metadata, and validates the packaged build. |
| `VERSION` | Sets the release number used in the package filename and mapped into PS4 metadata. |

The application opens the original websites directly, so the site controls and video player behavior come from the website and the PS4 browser.

### Build on Linux

Install Clang, LLD, Python 3 with Pillow, and DejaVu Sans fonts. Extract [OpenOrbis v0.5.4](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/tag/v0.5.4). Its bundled PkgTool.Core requires OpenSSL 1.1 at runtime. On newer distributions, use a compatible user-space library directory.

```sh
export OO_PS4_TOOLCHAIN=/absolute/path/to/OpenOrbis/PS4Toolchain
./build.sh
```

The script writes the validated `.pkg` to `build/`. Set `CLANG` or `LLD` to override the tool paths.

## Beta versioning

Each testing iteration increments the last digit. After `0.0.9` comes `0.1.0`, and after `0.9.9` comes `1.0.0`. Beta tags use the `v` prefix, and GitHub marks the releases as prereleases.

The browser dialog layout follows published [PStream ABI notes](https://github.com/ducky-ux1/PStream/blob/d1430574f48041f74105ea99ee9ff7cf063dd2ad/ps4/include/ps4_web_browser.h). The build uses tools and sample runtime files from [OpenOrbis](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain).
