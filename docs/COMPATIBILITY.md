# Compatibility and known limitations (0.1.0)

## OBS versions

| OBS | Status |
|---|---|
| 31.1.1 | Build target (SDK pinned in `buildspec.json`). APIs checked against its headers. |
| ≥ 31.0 | Expected to work (libobs keeps plugin ABI backward compatibility). |
| 33.0.3 | The developer's OBS version. **Not yet tested** (see Test report). |
| < 31.0 | Not supported. |

**Really tested OBS versions: none yet.** No binary was built or run in the
development environment (no C++ toolchain installed there; builds are produced
by GitHub Actions). This list will be updated with versions on which the
acceptance test (`scripts/acceptance/Run-AcceptanceTest.ps1`) has passed.

obs-websocket: API version 3 (OBS 28+ built-in server). If obs-websocket is
missing, remote control is disabled; everything else works.

## Known limitations

1. **Codec / frame-rate / audio-track metadata are not displayed.** Decoding is
   delegated to OBS's own Media Source (see ARCHITECTURE.md), and libobs does not
   expose these details publicly. The dock shows file presence and the duration
   detected by OBS. Linking FFmpeg directly was rejected because it would tie the
   plugin binary to one FFmpeg ABI and break on OBS updates.
2. **Hardware decoding status is "requested", not "confirmed"**: OBS decides and
   falls back to software silently; libobs offers no query for the active decoder.
3. **Letter spacing** is not supported by OBS text sources and is therefore not
   available. **Outline size** and **gradient direction** are only configurable on
   Windows (GDI+); on Linux/macOS (FreeType 2) the outline has a fixed width and
   the gradient is vertical.
4. **Existing-source overtime** renders the video of that source but does not mix
   its audio (it keeps its own mixer entry).
5. **Loop seamlessness depends on the file**: only videos designed to loop can
   loop imperceptibly. OBS's media source loops at the demuxer level; a tiny audio
   gap at the loop point can exist for some containers/codecs. The dock and
   `GetStatus` report measured loops and stall ticks.
6. **Video sync correction granularity**: drift is checked every 2 s and
   corrected by seeking only beyond 2.5 s (a real stall). Smaller corrections
   would break the audio sent to the stream (libobs re-syncs audio timestamps
   only on jumps above 2 s), so small drifts are not corrected.
7. **Countdown placement in the main source** is relative to the canvas; use the
   independent *Stream Introduction Countdown* source for free placement.
8. **Several Stream Introduction sources** show the same intro (one shared
   controller); only the first active one outputs audio.
9. **Preview** uses a windowed OBS projector of the source, not an embedded view.
10. **Flatpak (Linux)** packaging is not provided.
11. Warnings are not treated as errors in CI presets until the code base has
    been compiled on all platforms once.
12. **No Audio Mixer entry for Stream Introduction.** libobs does not allow a
    composite source to also be an audio source, so the source is mixed into
    its scene (like a nested scene). Volumes, fades and monitoring are in the
    dock's Audio tab; audio tracks are in the source properties. OBS's own
    mixer fader, filters and Advanced Audio Properties are not available for it.
13. **Stream Introduction Countdown is empty while idle** by design (it would
    otherwise show on stream). Enable *Show the full countdown while idle* in
    its properties to place it; turn it off before going on air.
