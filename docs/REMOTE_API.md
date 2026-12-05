# Remote API (obs-websocket)

StreamPrelude registers an obs-websocket **vendor** named `StreamPrelude`. It does
not open any network port itself: it is reachable through the obs-websocket
server built into OBS 28+ (Tools → WebSocket Server Settings).

Call requests with obs-websocket's `CallVendorRequest`:

```json
{ "op": 6, "d": { "requestType": "CallVendorRequest", "requestId": "1",
  "requestData": { "vendorName": "StreamPrelude", "requestType": "StartIntro", "requestData": {} } } }
```

The vendor response is in `responseData.responseData`.

## Requests

| Request | Input | Result |
|---|---|---|
| `StartIntro` | – | Starts from zero (protected against duplicate triggers within 2 s). |
| `PauseIntro` | – | Only during the intro. |
| `ResumeIntro` | – | |
| `ResetIntro` | – | Back to READY, media cued on the first frame. |
| `SkipToOvertime` | – | |
| `GoLive` | – | Switches to the destination scene. |
| `StopIntro` | – | Back to IDLE (never stops the stream). |
| `GetStatus` | – | Status object (below). |
| `GetProfiles` | – | `{ profiles: [{name}], activeProfile }` |
| `SetActiveProfile` | `{ "profileName": "Gaming" }` | Deferred until the end of a running intro (`profileChangePending`). |

Command responses: `{ ok, result: "accepted" | "ignored" | "rejected", state }`.
`ignored` = already in that situation (e.g. pausing a paused intro), `rejected` =
not valid in the current state. Errors: `{ ok: false, error: "<key>" }` with keys
`Remote.Error.UnknownRequest`, `Remote.Error.MissingProfileName`,
`Profile.Error.NotFound`, …

## Status object

```json
{
  "ok": true, "state": "OVERTIME_RUNNING", "previousState": "OVERTIME_RUNNING",
  "profile": "Gaming", "runId": 3,
  "countdownTotalMs": 300000, "remainingMs": 0, "elapsedMs": 342120,
  "overtimeMs": 42120, "countdownExpired": true, "introProgress": 1.0,
  "profileChangePending": false,
  "error": "", "errorDetail": "", "warning": "", "warningDetail": "",
  "stats": { "overtimeLoops": 1, "overtimeStallTicks": 0, "introResyncs": 0, "lastIntroDriftMs": 12 }
}
```

States: `IDLE, PRELOADING, READY, INTRO_RUNNING, INTRO_PAUSED,
TRANSITION_TO_OVERTIME, OVERTIME_RUNNING, TRANSITION_TO_LIVE, COMPLETED, ERROR`.

## Events

Subscribe to vendor events (`EventSubscription::Vendors`, bit 1 << 9). On every
state change StreamPrelude emits `VendorEvent` with `vendorName: "StreamPrelude"`,
`eventType: "IntroStateChanged"` and the status object as `eventData` (without
`stats`).

## Stream Deck / Touch Portal

Any integration able to send obs-websocket requests works, e.g. the Stream Deck
"OBS Studio" plugin's *Raw WebSocket request* action, or Touch Portal's OBS
plugin, with the `CallVendorRequest` payload above. Hotkeys
(*Settings → Hotkeys → StreamPrelude: …*) are an alternative for any device that
can send key presses.
