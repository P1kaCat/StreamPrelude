# StreamPrelude

**Native OBS Studio plugin for livestream introductions**: an intro video with a
synchronized, fully customizable countdown, followed by an **overtime** video
that loops indefinitely until *you* decide to go live.

> 🇫🇷 StreamPrelude est un plugin natif pour OBS Studio : vidéo d'introduction +
> décompte synchronisé, puis vidéo « overtime » en boucle infinie jusqu'au
> passage au live. Guide en français : [docs/fr/GUIDE.md](docs/fr/GUIDE.md).

- No external service, no subscription, no script, no external app.
- C++20 · libobs · OBS Frontend API · Qt 6 · CMake · GPL-2.0-or-later.
- Windows x64 (priority), Linux x64, macOS (universal: ARM64 + x64).

## What it does

1. You press **Start Intro** (or a hotkey, Stream Deck, stream start…).
2. The intro video and the countdown start together (e.g. `05:00`).
3. At `00:00` StreamPrelude switches by itself to the overtime video, which loops
   forever (or an image, a color, the intro's last frame, or any OBS source).
4. When you are ready, press **Go Live**: StreamPrelude switches to your
   destination scene with the transition you chose.

StreamPrelude **never stops your stream**, and going live is **manual by default**.

## Components

| Component | What it is |
|---|---|
| **Stream Introduction** source | Renders the intro, overtime, countdown and audio (mixed into its scene, no own Audio Mixer entry). |
| **Stream Introduction Countdown** source | The countdown alone, to place freely in any scene. |
| **StreamPrelude** dock | Live control (state, countdown, buttons) + profile configuration. |
| Hotkeys | Start / Pause / Resume / Reset / Skip to overtime / Go live / Stop. |
| obs-websocket vendor `StreamPrelude` | Remote control for Stream Deck, Touch Portal, custom tools. |

## Install

See [docs/INSTALL.md](docs/INSTALL.md). Short version (Windows): run the
installer, or extract the ZIP into `C:\ProgramData\obs-studio\plugins\`, then
restart OBS and open **Docks → StreamPrelude**.

## Documentation

- [User guide](docs/USER_GUIDE.md) · [Guide utilisateur (FR)](docs/fr/GUIDE.md)
- [Installation](docs/INSTALL.md)
- [Remote API (obs-websocket)](docs/REMOTE_API.md)
- [Architecture](docs/ARCHITECTURE.md) · [Developer guide](docs/DEVELOPER.md)
- [Compatibility & known limitations](docs/COMPATIBILITY.md)
- [Test report](docs/TEST_REPORT.md) · [Performance](docs/PERFORMANCE.md)

## Building

```sh
# Unit tests only (no OBS SDK needed)
cmake -S tests -B build-tests && cmake --build build-tests && ctest --test-dir build-tests

# Full plugin (downloads the OBS SDK, obs-deps and Qt 6 per buildspec.json)
cmake --preset windows-x64 && cmake --build --preset windows-x64
```

Full instructions: [docs/DEVELOPER.md](docs/DEVELOPER.md). CI builds every
platform on GitHub Actions.

## License

GPL-2.0-or-later (see [LICENSE](LICENSE)). Third-party code:
nlohmann/json (MIT) and the obs-websocket API header (GPL-2.0-or-later), both in
`third_party/`.
