# Installation

Requires **OBS Studio 31.0 or newer** (64-bit). StreamPrelude is built against
the OBS 31.1.1 SDK (see `buildspec.json`); newer OBS versions keep the libobs
ABI backward compatible for plugins.

Download the package for your platform from the GitHub Release (or from the
artifacts of a CI run).

## Windows x64

**Installer** — run `streamprelude-0.1.0-windows-x64-installer.exe`. It installs
into `C:\ProgramData\obs-studio\plugins\streamprelude\` (the per-machine plugin
folder OBS 28+ loads). Uninstall from *Settings → Apps*.

**ZIP** — close OBS, extract `streamprelude-0.1.0-windows-x64.zip` into
`C:\ProgramData\obs-studio\plugins\` so you get:

```
C:\ProgramData\obs-studio\plugins\streamprelude\bin\64bit\streamprelude.dll
C:\ProgramData\obs-studio\plugins\streamprelude\data\locale\en-US.ini
C:\ProgramData\obs-studio\plugins\streamprelude\data\effects\prelude.effect
```

## Linux x64

Install the `.deb` package (`sudo apt install ./streamprelude-0.1.0-x86_64-linux-gnu.deb`).
It targets the official OBS PPA / distribution packages. Flatpak OBS needs a
Flatpak extension, which is not provided in 0.1.0.

## macOS (Apple Silicon and Intel)

Run the `.pkg` installer (installs into
`~/Library/Application Support/obs-studio/plugins/streamprelude.plugin`). Unsigned
CI builds must be allowed in *System Settings → Privacy & Security*.

## First run

1. Restart OBS. Open **Docks → StreamPrelude**.
2. Add a **Stream Introduction** source to your intro scene (*Sources → + →
   Stream Introduction*).
3. In the dock: choose the intro video, the countdown duration, the overtime
   video and the destination scene. Settings are saved automatically.
4. Press **Start Intro**.

Settings are stored in the OBS plugin config folder
(`%APPDATA%\obs-studio\plugin_config\streamprelude\` on Windows):
`profiles.json` (+ `.bak`) and `hotkeys.json`.

No development tools are needed to install the plugin, and no library already
provided by OBS (FFmpeg, Qt, libobs) is redistributed.
