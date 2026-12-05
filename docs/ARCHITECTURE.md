# Architecture

## Layers

```
┌──────────────────────────────────────────────────────────────────────────┐
│ UI (Qt 6)          src/ui/            PreludeDock, ColorButton           │
├──────────────────────────────────────────────────────────────────────────┤
│ OBS integration    src/obs/           module entry, sources, frontend,   │
│                    src/websocket/remote_api.cpp     hotkeys, ws vendor   │
│ Rendering          src/rendering/     Compositor (GPU), TextLayer        │
│ Media              src/media/media_layer.*  private ffmpeg/image sources │
├──────────────────────────────────────────────────────────────────────────┤
│ Core (pure C++20, no OBS/Qt — library `streamprelude-core`, unit-tested) │
│   timing/clock.hpp           monotonic clock, Stopwatch                  │
│   core/state_machine.*       explicit transition table                   │
│   core/intro_controller.*    single source of truth (state + time)      │
│   core/presentation.*        snapshot → what to draw / play              │
│   core/countdown_format.*    text formats                                │
│   media/playback_plan.*      duration-mismatch policies, sync targets    │
│   transitions/curves.*       visual mixes, equal-power audio, fades      │
│   profiles/profile_store.*   versioned JSON, migrations, atomic I/O     │
│   websocket/remote_commands.* transport-independent remote API          │
└──────────────────────────────────────────────────────────────────────────┘
```

Dependencies only point downwards; the core never includes OBS or Qt headers.
There are no circular dependencies.

## The controller

`IntroController` owns the state machine, the countdown `Stopwatch` and the
active profile. Everything else **observes snapshots** and **sends commands**:

- The dock, hotkeys, triggers and obs-websocket call `dispatch(Event)`.
- `tick()` is called once per rendered frame (`obs_add_tick_callback`); it only
  detects time boundaries (countdown expiry, end of a transition, timeouts).
- Renderers call `snapshot()` in `video_tick` and act on it.
- Listeners (frontend bridge, websocket events) receive state changes in order,
  outside the internal lock; re-entrant commands from a listener are queued.

### State machine

```
IDLE ─Start/Preload→ PRELOADING ─ok→ READY ─Start→ INTRO_RUNNING ⇄ INTRO_PAUSED
   ↑                    │fail                 │CountdownExpired / Skip
   │                    ↓                      ↓
   │                  ERROR          TRANSITION_TO_OVERTIME ─done→ OVERTIME_RUNNING
   │                                           │ GoLive (from READY..OVERTIME)
   │                                           ↓
   └──────────Stop (any)──────────── TRANSITION_TO_LIVE ─done→ COMPLETED ─Start→ PRELOADING
                                        │ failed (scene missing) → OVERTIME_RUNNING + warning
```

The table (`nextState`) is total and side-effect free. Repeated commands are
reported as `Ignored`, invalid ones as `Rejected`; nothing throws. A failed
scene switch never leaves the viewer on a black frame: the controller returns
to overtime and raises a warning.

## Time

- All times are `int64` nanoseconds from a **monotonic** clock
  (`os_gettime_ns`, same clock as the OBS video pipeline). Wall-clock changes
  (DST, NTP, manual changes) cannot affect it.
- `remaining = countdown − stopwatch.elapsed(now)` is recomputed from the start
  reference on every read: no per-frame decrement, no cumulative drift, no
  dependence on the frame rate (verified at 24–144 fps and with random jitter).
- Pauses are excluded by the `Stopwatch` (accumulated segments).
- When the countdown expires, overtime starts **at the exact boundary**
  (`overtimeStart = countdown`), not at the tick that noticed it, so overtime
  time is exact even after a stall.
- The dock's 100 ms QTimer only refreshes labels.

### Video ↔ countdown synchronization

The countdown is the reference. Every 2 s while the intro runs (after a 5 s
grace period following a start or resume), the source compares the media
position (`obs_source_media_get_time`) with `expectedMediaTime(elapsed, plan)`;
if the drift exceeds 2.5 s (a real decoder stall), it seeks the video back in
sync and counts a *resync*. The threshold must stay above libobs's audio
timestamp re-sync limit (`MAX_TS_VAR`, 2 s): a smaller seek leaves the media
source's audio behind the mix window and OBS drops it from the output. The last
measured drift and the resync count are exposed in the dock and in `GetStatus`.

## Media decoding — decision

StreamPrelude does **not** embed its own decoder. Each Stream Introduction
source owns private instances of OBS's own `ffmpeg_source` (intro, overtime,
music) and `image_source`, created with `obs_source_create_private` and attached
with `obs_source_add_active_child`. Rationale:

- the same FFmpeg build as OBS (no ABI mismatch, nothing redistributed),
- OBS's hardware decoding (`hw_decode`) and its automatic software fallback,
- frames stay on the GPU path OBS already uses for media sources.

Children keep their files open while hidden (`close_when_inactive=false`) and are
driven exclusively by StreamPrelude (`restart_on_activate=false`), which makes
preloading possible: on READY each video is cued on its first frame, paused.

Consequence: per-file codec / frame-rate / audio-track details are not available
through public libobs APIs; the dock shows the duration detected by OBS and the
file status. See COMPATIBILITY.md.

## Overtime loop

The overtime child uses `looping=true`: FFmpeg-level looping inside OBS's media
pipeline, without re-creating the source or reopening the file, so the loop
point does not go through a black frame or a re-buffer. The source measures the
loop behavior instead of assuming it: it counts loops (media time wrapping) and
*stall ticks* (frames during overtime where the child was not in the PLAYING
state). A loop is only as seamless as its content: a file whose first and last
frames/samples do not match cannot loop imperceptibly.

## Rendering

`video_render` composites layers with a small effect (`data/effects/prelude.effect`)
into premultiplied-alpha textures (`gs_texrender`): intro, optional black layer,
overtime layer (video / image / color / existing source), then the text. All work
is per-frame GPU drawing; nothing blocks the render thread (file I/O happens in
OBS's media threads, profile I/O on the UI thread).

Text is produced by a private OBS text source (GDI+ on Windows, FreeType 2
elsewhere) and composited with opacity, shadow (drawn by the compositor), scale
and animations.

## Audio

The Stream Introduction source is a *composite* source
(`OBS_SOURCE_COMPOSITE` + `audio_render`, without `OBS_SOURCE_AUDIO`, which
libobs refuses for composites): it mixes its children's audio with
per-buffer linear gain ramps (no clicks), equal-power crossfades between intro
and overtime, fade-in at start and fade-out when going live. Like a nested scene,
its audio is mixed into the scene that contains it and reaches the stream and
recording through that scene; it has no Audio Mixer entry of its own. If
several Stream Introduction sources are active, exactly one (the first active)
outputs audio to avoid doubled playback. External music is a third child that
is started once per run and is never restarted between intro and overtime.

## Going live

On entering TRANSITION_TO_LIVE the frontend bridge queues a UI task that switches
to the destination scene (`obs_frontend_set_current_scene`, or in Studio Mode
`set_current_preview_scene` + `preview_program_trigger_transition`). An optional
transition override (cut / fade / fade to black) is applied and the user's
transition is restored afterwards. Completion is detected through
`OBS_FRONTEND_EVENT_TRANSITION_STOPPED` (or the scene change for cuts), with a
timeout fallback.

## Threads

| Thread | Work |
|---|---|
| UI | dock, frontend events, scene switching, profile save |
| Graphics | controller tick, source `video_tick` / `video_render` |
| Audio | `audio_render`, `enum_active_sources` |
| obs-websocket | vendor requests (thread-safe controller calls) |

Child pointers never change after `create`, so the audio thread reads them
without locks; gains are exchanged through atomics.

## Profiles

`profiles.json` in the plugin config folder: `{schema_version, active, profiles[]}`.
Each schema bump adds one migration function (`kMigrations`); schema 0 is the
minimal hand-written import format. Writes are atomic (temp file + rename, with a
`.bak` of the previous good file used for recovery).
