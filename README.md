# Orbis Cinema

Orbis Cinema is an experimental PS4 homebrew launcher for CNO, Fli and the FMHY video directory. The TV-sized source menu starts on CNO. Use D-pad left or right to choose a site, Cross to open it, and Circle to exit the launcher. Close the browser dialog to return to the source menu.

Each site opens directly in the PS4's system browser dialog. Navigation, JavaScript, video decoding and fullscreen depend on the PS4 firmware and the site's current player. The launcher starts no local server and uses no embedded service credentials.

## Install

On a PS4 already set up to run homebrew packages, copy `Orbis-Cinema-PS4-v1.0.0.pkg` to the root of an exFAT or FAT32 USB drive. Open the console's homebrew package installer, select the file, and launch **Orbis Cinema** from the home screen.

This build has passed OpenOrbis package validation. Launch, controller navigation, and site playback still need testing on physical PS4 hardware. A useful first test is to open CNO, start a video, try fullscreen and seeking, and then close the browser to confirm the menu returns. Repeat with Fli. If playback fails, record the console firmware, site and symptom.

## Build on Linux

Install Clang and LLD, Python 3 with Pillow, and the DejaVu Sans fonts. Download and extract the [OpenOrbis v0.5.4 release](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/tag/v0.5.4). The bundled PkgTool.Core requires OpenSSL 1.1 at runtime. On newer distributions, provide it from a compatible user-space library directory or build on a compatible system.

```sh
export OO_PS4_TOOLCHAIN=/absolute/path/to/OpenOrbis/PS4Toolchain
./build.sh
```

The script generates the menu artwork, builds the executable, and validates `build/Orbis-Cinema-PS4-v1.0.0.pkg`. Override `CLANG` or `LLD` if the tools are installed under different names.

## References

- [OpenOrbis PS4 Toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) provides the SDK, package tools and sample runtime files used by the build.
- [PStream PS4 browser dialog ABI notes](https://github.com/ducky-ux1/PStream/blob/d1430574f48041f74105ea99ee9ff7cf063dd2ad/ps4/include/ps4_web_browser.h) informed the browser dialog parameter layout.
