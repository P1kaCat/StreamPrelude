# Changelog

All notable changes are documented here. The project follows
[Semantic Versioning](https://semver.org/).

## [0.1.3] - Unreleased

### Fixed
- **Video audio heard on the monitoring device but not on stream / recording.**
  The video drift correction seeked the intro whenever it was more than 250 ms
  off the countdown (checked every second), which happens right after every
  start while the decoder spins up. Each seek shifted the source's audio
  timestamps by less than libobs's 2 s re-sync threshold, so its audio fell
  behind the mix window: OBS raised audio buffering to the maximum and kept
  dropping it ("audio is lagging ... Restarting source audio" in the log).
  Drift is now corrected only beyond 2.5 s (real stalls), with a 5 s grace
  period after starting or resuming.
- Cueing no longer plays the media briefly, and hidden layers are kept paused,
  so no stale audio raises OBS's global audio buffering (latency).

## [0.1.2] - 2026-12-05

### Fixed
- **Embedded audio of the intro / overtime videos could be inaudible.** The
  composite audio mix took its reference timestamp from every child source,
  including silent ones (paused overtime, intro after the switch, music when
  unused) that can hold stale audio with an old timestamp; the audible child
  then fell outside the 1024-frame buffer and was dropped. Only children that
  are audible now (or were in the previous buffer) take part in the mix.

### Added
- Volumes and fades are applied as the child sources' libobs volume, so the
  monitoring device hears exactly what is mixed.
- Audio monitoring option, immediate cut on go-live option, configurable
  intro → overtime audio crossfade.
- Audio tracks 1–6 in the Stream Introduction properties.
- Dock: per-layer audio activity (level in dB) and "no audio track" detection.
- Audio modes renamed: Embedded / External / Mixed / Muted (Embedded is the
  default; existing profiles keep their setting).

## [0.1.1] - 2026-12-05

### Fixed
- **Stream Introduction** was missing from *Sources → +*: libobs refused to
  register it because it combined `OBS_SOURCE_AUDIO` with `OBS_SOURCE_COMPOSITE`.
  It is now a composite source only; its audio is mixed into its scene.
- *Start intro* did nothing visible without a Stream Introduction source or with
  a missing video: the dock (and the log, for hotkeys / obs-websocket / triggers)
  now states why the intro cannot start. Solid-color overtime needs no video.

### Added
- Countdown source: optional placement preview while idle (off by default).
- Ubuntu `.deb` package (the Debian maintainer field was missing).

## [0.1.0] - 2026-12-05

### Added
- **Stream Introduction** source: intro video + countdown, automatic switch to an
  endlessly looping overtime (video, image, color, last intro frame or existing
  source), intro → overtime transitions (cut, fade, fade to black, crossfade).
- **Stream Introduction Countdown** source for free placement.
- Explicit state machine (IDLE … ERROR) and monotonic, drift-free countdown with
  pause support and video drift correction.
- Duration mismatch policies: stop, loop, freeze, match video, adapt speed.
- Customizable countdown (formats, font, color, outline, shadow, gradient,
  position, animations) and overtime display modes.
- Composite audio: per-layer volumes, fades, equal-power crossfade, external
  music continuing across phases, single audio owner.
- Go live to a destination scene (Studio Mode aware, optional transition override).
- Qt 6 dock with live control and tabbed configuration; profiles with
  create/rename/duplicate/delete/import/export, versioned schema, atomic saves.
- Triggers: stream start, intro scene, source activation, hotkeys, obs-websocket
  vendor requests and `IntroStateChanged` events.
- English and French translations.
- CI: unit tests (3 OS × Debug/Release), sanitizers, static analysis, plugin
  packages, Windows installer.
