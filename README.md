<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/icon-dark.png">
  <img src="docs/icon.png" alt="Phoenix Stereo" width="128">
</picture>

# Phoenix Stereo

**Better sounding Discord: true stereo, bitrates up to 510 kbps, and full control over the Opus encoder.**

[![Download](https://img.shields.io/badge/Download-latest%20release-2ea44f?logo=github)](https://github.com/9at00/phoenix-stereo/releases/latest)
![Platform](https://img.shields.io/badge/Windows-10%20%2F%2011-111)
![Language](https://img.shields.io/badge/C%20%2F%20C%2B%2B-Win32%20%2B%20GDI%2B-111)

[Download](#download) · [Features](#features) · [Usage](#usage) · [Build from source](#build-from-source) · [العربية](README.ar.md)

</div>

---

## Overview

Phoenix Stereo is a small Windows app (one exe, nothing to install) that patches Discord's voice engine (`discord_media_core.dll`) so it sends your voice at the highest quality Opus supports. It finds your Discord installs by itself (Stable, PTB, Canary and Development) and keeps a copy of the original file, so you can go back with one click.

<div align="center">

<img src="docs/app-basic.png" alt="Basic tab" width="400"> <img src="docs/app-advanced.png" alt="Advanced tab" width="400">

</div>

## Features

| | |
|---|---|
| 🎧 **True stereo** | Turns the whole capture and encode path into two channels, or mono if you prefer |
| 📶 **Custom bitrate** | 64 to 510 kbps, CBR or VBR |
| ⚙️ **Full Opus control** | Complexity, bandwidth and its upper limit, signal type, application mode, LSB depth, FEC, packet loss, and prediction off |
| 🎙️ **Voice processing** | Switch each stage on its own: echo cancellation (AEC), Krisp, auto gain (AGC) and Windows ducking, plus DTX/VAD |
| 🔁 **Auto patch** | Patches again by itself after each Discord update |
| ⬆️ **Safe self-update** | Checks size and SHA-256 before installing a new version, and goes back to the old one if anything fails |
| ↩️ **One-click restore** | Puts the original file back from the backup |
| 🌐 **English and Arabic** | Full interface in both, with RTL support |

## Download

Get `phoenix-stereo.exe` from the **[latest release](https://github.com/9at00/phoenix-stereo/releases/latest)**.

> [!TIP]
> Keep the app in a folder you can write to, such as your desktop or user folder, so it can update itself. Updates don't work from `Program Files`.

## Usage

1. Open `phoenix-stereo.exe`. If it opens in Arabic, press **English** at the top.
2. Pick the Discord builds to patch, and set your options in the **Basic** and **Advanced** tabs.
3. Press **Patch**, then restart Discord.
4. To go back to the original, press **Restore**.

> [!NOTE]
> If you change options after patching, press **Patch** again to apply them.
> Coming from a version older than 1.0.2? Press **Restore**, then **Patch**, because older versions didn't apply the options correctly.

### Command line

```text
phoenix-stereo.exe --status
phoenix-stereo.exe --patch   [--channel stable|ptb|canary|development] [--bitrate 64..510]
                             [--complexity 0..10] [--channels 1|2] [--vbr 0|1] [--fec 0|1] ...
phoenix-stereo.exe --restore [--channel ...]
phoenix-stereo.exe --auto 0|1
```

## Sunbird plugin

The same stereo patch as a Sunbird plugin. It changes Discord's voice engine in memory only, so Discord's files stay as they are.

1. Download [`phoenix-stereo.js`](https://raw.githubusercontent.com/9at00/phoenix-stereo/main/sunbird/phoenix-stereo.js) (right click, **Save link as**) into `%LOCALAPPDATA%\DiscordPhoenix\sunbird\plugins`.
2. Restart Discord, turn the plugin on, and allow its native library when asked. The plugin downloads `phoenix-stereo.dll` and checks its SHA-256.
3. Restart Discord once more. The microphone is stereo from that start on.

Bitrate and raw audio are in the plugin's settings, and **Show status** tells you whether it is active. Don't use the plugin on a Discord that the app has already patched: press **Restore** in the app first.

To build the library yourself, run `sunbird\build.ps1` with MinGW-w64 `gcc` on `PATH`. The result is in `dist\sunbird`.

## How it works

- Looks for `discord_media_core.dll` in the `phoenix-*` folders under `%LOCALAPPDATA%\Discord*`.
- Finds what to patch by byte signatures instead of fixed addresses, so it keeps working across Discord updates as long as the underlying code stays the same.
- Adds a small hook before `opus_encoder_ctl`, generated from your options when you patch, and places it in unused gaps (int3) in the code section.
- Saves the original as `discord_media_core.dll.stock.bak`, replaces the file safely, and goes back to the original if anything fails.

## Build from source

**Requires:** Visual Studio 2026 or later with the *Desktop development with C++* workload.

```powershell
.\build-msvc.bat
```

The result is `dist\phoenix-stereo.exe`. If Visual Studio isn't in its default location, change the `VS` variable in `build-msvc.bat`.

### Project layout

```text
src/
  main.c        entry point and command line
  ui.cpp        interface (GDI+, transparent window, English/Arabic)
  engine.c      PE parsing, signature search and hook generation
  install.c     finding Discord installs, backup and replacement
  settings.c    registry settings and auto patch
  update.c      self-update from GitHub Releases
  version.h     version number (the only place it is set)
sunbird/        the Sunbird plugin, its native library and build script
release.ps1     bumps the version, builds and publishes a release
```

## Disclaimer

This project is not affiliated with or endorsed by Discord Inc. Modifying the client may violate Discord's Terms of Service; use it at your own risk. Every patch can be undone with **Restore**.

---

<div align="center">

<sub>Made by <b>9at</b> · Based on <a href="https://github.com/w8fyz/phoenix-stereo">phoenix-stereo</a> by yvq &amp; fy5</sub>

</div>
