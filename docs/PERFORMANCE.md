# Performance

## Measured results

**None yet.** No build has been run, so no figure is published. Measurements
will be added here after running the protocol below on the reference machine
(Ryzen 9 9950X3D, RTX 3060 12 GB, 32 GB DDR5, Windows x64, OBS 2560×1440 @ 60 fps).

## Design choices that bound the cost

- Decoding uses OBS's own Media Source pipeline with hardware decoding enabled
  by default (software fallback by OBS).
- Hidden media is paused: the intro stops decoding once the overtime is fully
  visible; everything is paused when Idle / Live / Error.
- Per frame: one controller snapshot per source, a few GPU draws (≤ 4 layers +
  text), no file I/O, no allocation-heavy work except a short style string
  comparison for the text layer.
- Text is re-rasterized only when the string or style changes (≈ once per second).
- The dock refreshes labels at 10 Hz; file checks run every 3 s.
- No extra process, thread, network server or polling loop.

## Measurement protocol

1. OBS 2560×1440 @ 60 fps, a scene with the Stream Introduction source
   (1080p60 H.264 intro + 30 s overtime), hardware decoding on.
2. Baseline: same scene with the source hidden and the intro stopped, 5 minutes.
3. Run `scripts/acceptance/Run-AcceptanceTest.ps1 -OvertimeLoops 120`.
4. Record: OBS *Stats* dock (CPU usage, average render time, rendering lag /
   skipped frames), Task Manager GPU *Video Decode* and *3D* engines, OBS private
   memory (logged by the script every 15 s), StreamPrelude loop stall ticks and
   resyncs (`GetStatus.stats`).
5. Repeat with hardware decoding off, and at 30 / 120 fps.

Report the deltas against the baseline, not absolute numbers.
