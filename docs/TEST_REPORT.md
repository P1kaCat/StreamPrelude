# Test report — StreamPrelude 0.1.0

Status as of 2026-12-05.

## Summary

| Suite | Where | Status |
|---|---|---|
| Unit tests (core) | `tests/`, CI `unit-tests.yaml` | **Not executed yet** — written; first execution happens on the first CI run |
| Sanitizers (ASan/UBSan, TSan) | CI | **Not executed yet** |
| Static analysis (cppcheck, clang-tidy) | CI | **Not executed yet** |
| Plugin build (Windows / Linux / macOS) | CI `build-project.yaml` | **Not executed yet** |
| Acceptance test with real OBS | `scripts/acceptance/Run-AcceptanceTest.ps1` | **Not executed** — requires an installed build and a running OBS |

Nothing in this repository has been compiled or run yet: the development
machine had no C++ compiler, and the chosen workflow is to build on GitHub
Actions. No test is claimed as passed. Update this file with the CI results.

What *was* verified locally:

- every libobs / obs-frontend-api symbol, callback signature and source setting
  name used by the plugin exists in the OBS 31.1.1 headers / plugin sources;
- the obs-websocket vendor API header compiles as C++ (by inspection);
- all PowerShell scripts parse without errors (PowerShell parser);
- en-US and fr-FR locale files contain exactly the same keys, and every key used
  in the source exists.

## Unit test inventory (`tests/`)

| File | Covers |
|---|---|
| `test_state_machine.cpp` | nominal path, pause/resume rules, Stop/Fault from every state, go-live availability, command names |
| `test_controller.cpp` | immediate start, renderer preload confirmation and stale reports, preload failure & timeout, **acceptance scenario (300 s intro, 120 × 30 s overtime with random 4–40 ms frame jitter, go live, restart from zero)**, frame-rate independence 24–144 fps, exact overtime boundary after a 3 s stall, pause, skip/reset, go live from Ready, failed live transition → overtime, live timeout, auto go-live opt-in, deferred profile change, duration matching, rejected/repeated commands, faults, re-entrant listeners, 4-thread concurrent commands |
| `test_timing_media.cpp` | stopwatch, all countdown formats, playback policies, sync targets, transition curves bounds, equal-power crossfade, audio gains/fades/music continuity, trigger guard, color conversion |
| `test_presentation.cpp` | idle display, final color, overtime display modes, crossfade midpoint, last-frame mode, countdown disabled, audio fade while going live |
| `test_profiles.cpp` | CRUD, full round trip (UTF-8 names), migration from schema 0, newer schema rejected, malformed fields, atomic save + backup recovery after corruption, export/import with name collision |
| `test_remote.cpp` | every documented request, command flow, profiles, status payload |

## Real-OBS acceptance scenario

`scripts/acceptance/New-TestMedia.ps1` generates a 300 s intro (burnt-in clock)
and a 30 s loopable overtime with FFmpeg. `Run-AcceptanceTest.ps1` then runs the
13-step scenario of the specification through obs-websocket and writes
`acceptance-report.txt` (countdown vs wall-clock drift, video drift, resyncs,
loops, stall ticks, OBS memory growth, program scene after Go Live, restart).
