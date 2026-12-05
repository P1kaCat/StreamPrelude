# User guide

## The dock

**Control section** (top): current state, live countdown, overtime time,
progress bar, active profile, media status, decoding mode and loop statistics,
plus the buttons. Buttons are enabled only when the action makes sense.

| Button | Available when |
|---|---|
| Start Intro | Idle, Ready, Live (restart), Error |
| Pause / Resume | intro running / paused |
| Reset | anything but Idle — back to the first frame, ready to start |
| Skip to Overtime | Ready, intro running or paused |
| Go Live | from Ready until overtime |
| Stop | anything but Idle |
| Preview | opens a windowed projector of the Stream Introduction source |

**Profile bar**: select the active profile; the `…` menu creates, renames,
duplicates, deletes, imports and exports profiles (JSON files).

**Tabs**: Intro · Overtime · Countdown · Audio · Transitions · Automation.
Every change is saved automatically (about 0.4 s after you stop editing). If an
intro is running, changes are applied **after** it (the profile label shows
"changes apply after this intro"), so a live intro is never disrupted.

## Typical setup (5-minute intro)

- *Intro* tab: Duration `00:05:00`, Intro video `intro.mp4` (5 min),
  Destination scene `Gameplay`.
- *Overtime* tab: content *Looping video*, `overtime.mp4` (30 s); *When the
  countdown reaches zero*: e.g. *Show a custom text* "Starting any moment...".
- Add the **Stream Introduction** source to your "Starting soon" scene.
- Before going on air: **Start Intro**. At 00:00 the overtime starts by itself
  and loops until you press **Go Live**.

## When the video and the countdown have different durations

| Rule | Effect |
|---|---|
| Play once, then stop | the video plays once; if it is shorter, nothing is shown after it ends |
| Loop the video | the video repeats until the countdown ends |
| Freeze on the last frame | the last frame stays until the countdown ends |
| Match the countdown to the video | the countdown takes the video's duration |
| Change playback speed | speed = video / countdown (1–200 %); only when you choose it |

Durations within 100 ms are considered equal. Your files are never modified.

## Overtime content

Looping video · Static image · Solid color · Last frame of the intro · Existing
OBS source (any video source except one containing a Stream Introduction, which
would loop on itself). The audio of an existing source is not mixed by
StreamPrelude (it keeps its own mixer entry).

For a seamless loop, prepare an overtime video whose last frame and last audio
samples continue into its first ones. StreamPrelude reports the number of loops
and of *stall ticks* (frames where the loop was not playing) in the dock.

## Countdown

Formats: `MM:SS`, `HH:MM:SS`, "4 min 05 s", seconds only. Style (separately for
the countdown and for the overtime text): font, size, bold/italic, color,
opacity, outline, shadow, gradient, alignment, position (0–1 of the canvas),
margins, scale. Animations: fade in, pulse, bounce on each second, color change
during the last N seconds. Uncheck *Show the countdown* to disable all text.

For free placement, add the **Stream Introduction Countdown** source to any
scene (it is sized to the text; move/resize it like any source) and set the
main source's *Countdown text* property to *Hide in this source*.

## Audio

Choose *Audio from the videos*, *External music only*, *Videos and external
music* or *Silent*. Volumes per layer plus overall volume, mute, fade in, fade
out when going live. Intro → overtime uses an equal-power crossfade following
the visual transition. External music continues across intro and overtime
without restarting. Like a nested scene, the source has no entry of its own
in the OBS Audio Mixer: its audio goes out through the scene that contains it.
Adjust levels, fades, the intro → overtime crossfade, monitoring and the
immediate cut on go-live in the dock's Audio tab; choose audio tracks 1–6 in
the source properties. The dock shows the audio level actually received from
each layer, or "no audio track" when a file has none.

## Transitions

- *Intro → overtime*: Cut, Fade, Fade to black, Crossfade, with a duration.
  Rendered inside the source, independent from scene transitions.
- *Overtime → destination scene*: current OBS transition, or force Cut / Fade /
  Fade to black with a duration (your OBS transition is restored afterwards).

## Automation

- Start when streaming starts.
- Start when a given scene goes to Program.
- Start when a Stream Introduction source goes to Program.
- Hotkeys: *Settings → Hotkeys → StreamPrelude: …* for every action.
- Remote control via obs-websocket (Stream Deck, Touch Portal…): see
  [REMOTE_API.md](REMOTE_API.md).
- Optional: go live automatically after N seconds of overtime (off by default).

Duplicate triggers within 2 seconds are ignored, and a trigger never restarts an
intro that is already running.

**Studio Mode**: selecting a scene in the preview never starts anything. Only a
scene or source that reaches *Program* can trigger; you can disable triggers in
Studio Mode altogether. *Go Live* switches the preview to the destination scene
and performs the transition to Program.

## Errors

Errors are shown in the dock in plain language (e.g. "Intro video not found —
C:\Videos\intro.mp4"). A missing destination scene or a failed scene switch keeps
the overtime running and shows a warning. StreamPrelude never stops your stream.
