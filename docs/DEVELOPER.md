# Developer guide

The project is based on the official
[obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate): its
`cmake/`, `build-aux/`, `.github/actions` and `.github/scripts` are kept as-is
(except Windows packaging, which also builds an Inno Setup installer).

## Layout

```
src/core/          state machine, controller, presentation, formatting (pure C++)
src/timing/        monotonic clock, stopwatch (pure C++)
src/media/         playback_plan (pure) · media_layer (OBS child sources)
src/transitions/   transition / audio curves (pure)
src/profiles/      profile model, JSON schema, migrations, atomic I/O (pure)
src/rendering/     GPU compositor, text layer (OBS graphics)
src/obs/           module entry, sources, frontend bridge, hotkeys, context
src/websocket/     remote_commands (pure) · remote_api (obs-websocket glue)
src/ui/            Qt 6 dock
data/              locale (en-US, fr-FR), effects
tests/             unit tests (no OBS), standalone CMake project
scripts/acceptance real-OBS acceptance test + test media generator
third_party/       nlohmann/json 3.11.3 (MIT), obs-websocket-api.h (GPL-2.0+)
```

## Reproducible builds

Requirements: CMake ≥ 3.28, and per platform:

| Platform | Toolchain |
|---|---|
| Windows | Visual Studio 2022 (Desktop C++), PowerShell 7 |
| macOS | Xcode 16 |
| Ubuntu 24.04 | `gcc`/`g++` 13, `ninja-build`, `pkg-config`, OBS PPA packages (see `.github/scripts/utils.zsh/setup_ubuntu`) |

The template downloads the exact OBS sources (31.1.1), obs-deps and Qt 6
pinned with SHA-256 in `buildspec.json`.

```powershell
# Windows
cmake --preset windows-x64
cmake --build --preset windows-x64 --config RelWithDebInfo
cmake --install build_x64 --prefix release/RelWithDebInfo --config RelWithDebInfo
```

```sh
# macOS
cmake --preset macos && cmake --build --preset macos --config RelWithDebInfo
# Ubuntu
cmake --preset ubuntu-x86_64 && cmake --build --preset ubuntu-x86_64
```

Or use the CI scripts locally: `.github/scripts/Build-Windows.ps1`,
`.github/scripts/build-macos`, `.github/scripts/build-ubuntu`.

## Tests

```sh
cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=Debug
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
# sanitizers (GCC/Clang)
cmake -S tests -B build-asan -DSTREAMPRELUDE_SANITIZE=ON && cmake --build build-asan && ctest --test-dir build-asan
```

`streamprelude-tests <filter>` runs only test cases whose name contains `filter`.

Tests that need a real OBS instance are in `scripts/acceptance/`
(`Run-AcceptanceTest.ps1`, driven through obs-websocket); they are never run by
CI and never reported as passed unless actually executed.

## CI (GitHub Actions)

- `push.yaml` / `pr-pull.yaml` → `unit-tests.yaml` (Debug + Release on Windows,
  Linux, macOS; ASan/UBSan; TSan; cppcheck; clang-tidy) and `build-project.yaml`
  (template: plugin build + packages for every platform, uploaded as artifacts).
- Pushing a tag `X.Y.Z` (or `X.Y.Z-beta1`) creates a draft GitHub Release with
  all packages.

## Conventions

- No OBS or Qt include in the core; no user-visible string in the core (only
  locale keys such as `Error.IntroFileMissing`, translated by the UI).
- Every libobs / frontend function used was checked against the OBS 31.1.1
  headers. Do not add API calls without checking the headers of the minimum
  supported version.
- Formatting: `.clang-format` from the template (`clang-format -i src/**/*.cpp`).
- New profile fields: add to `settings.hpp`, `profile_store.cpp` (both
  directions) and a test; bump `kProfileSchemaVersion` + add a migration only
  for incompatible changes.
