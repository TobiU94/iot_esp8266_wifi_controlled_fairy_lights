# Data Model: Lamp Finds Its Way Back onto Wi-Fi

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md) | **Date**: 2026-12-15

Everything here is held in RAM by the core `WifiSupervisor` and starts fresh at every boot
(spec FR-016), except the **saved network**, which lives in the ESP8266 SDK's flash area
and is only touched by the adapters. Times are `IClock` milliseconds with wrap-safe
subtraction; ages reported in seconds use a 64-bit uptime, as `OtaUpdater` does (spec 002
data model).

**Terms**: the spec's "setup network" is the code's *setup portal* (`ISetupPortal`): the
lamp's own open Wi-Fi network `FairyLight-Setup` with its setup pages. Same thing.

## WifiPhase (state machine)

| Phase | Meaning | Setup network | Station |
|---|---|---|---|
| `FirstAttempt` | Power-on with a saved network; trying it for up to `FIRST_ATTEMPT_MS` | closed | joining |
| `SetupWindow` | First attempt failed; setup network open for up to `PORTAL_WINDOW_MS` | open | kicked every `RETRY_INTERVAL_MS`, not while a device is on the setup network (research R3) |
| `SetupOnly` | No saved network; setup network open without limit (FR-005) | open | off (nothing to join; `open()` doesn't switch it on, research R3) |
| `Searching` | Not joined, setup network closed for the rest of this boot | closed | kicked every `RETRY_INTERVAL_MS` |
| `Joined` | Connected to the home network | closed | connected |
| `Lost` | Was joined in this boot, connection lost | closed (never opens, FR-011) | kicked every `RETRY_INTERVAL_MS` |

### Transitions

```text
boot ─┬─ saved network, normal start ──────────> FirstAttempt
      ├─ saved network, after self-restart ────> Searching          (R7, FR-012: no window)
      └─ no saved network ─────────────────────> SetupOnly

FirstAttempt ── joined ─────────────────────────> Joined
FirstAttempt ── FIRST_ATTEMPT_MS passed ─────────> SetupWindow       (opens setup network)

SetupWindow ── saved network joined ────────────> Joined            (closes setup network, FR-008)
SetupWindow ── new network joined via setup ────> Joined            (new network saved)
SetupWindow ── new network failed ──────────────> SetupWindow       (old one restored, window restarts, FR-009)
SetupWindow ── window over ─────────────────────> Searching         (closes setup network, FR-007/FR-008;
                                                                     a connected device doesn't delay it)

SetupOnly  ── new network joined ───────────────> Joined
SetupOnly  ── new network failed ───────────────> SetupOnly         (failed details erased, research R6)

Searching  ── joined ───────────────────────────> Joined
Joined     ── connection lost ──────────────────> Lost              (lossCount++, lights untouched)
Lost       ── joined ───────────────────────────> Joined            (lastLossSeconds recorded)

Searching / Lost ── offline ≥ SELF_RESTART_MS and lights off ──> self-restart (FR-012)
```

Retry kicks (`tryJoin()`), as implemented in PR 2:

- `FirstAttempt`: one at `begin()`.
- `SetupWindow`: every `RETRY_INTERVAL_MS` from the opening, skipped while a device is on
  the setup network; one more at the close, because closing the setup network can change
  the radio's mode (FR-003).
- `Searching`: every `RETRY_INTERVAL_MS` from the last one.
- `Lost`: the first one `RETRY_INTERVAL_MS` after the loss (the SDK's own reconnect works
  first), then every `RETRY_INTERVAL_MS`.

Invariants (each pinned by a native test):

- The setup network is open only in `SetupWindow` and `SetupOnly`, which are only
  reachable before the first join of a boot (research R5).
- The supervisor never switches the lights (it reads `ILightState` only).
- A self-restart happens only when `lightsOn()` is false at that moment and the lamp has
  been offline for `SELF_RESTART_MS` without interruption. The "offline since" time is
  the boot time until the first join of a boot (after power-on or a self-restart alike),
  and the moment of loss in `Lost`. Every join restarts the count.
- No self-restart from `SetupWindow` or `SetupOnly` (the owner may be setting it up).

## ConnectionRecord (reported, FR-016)

| Field | Type | Meaning | Before first join |
|---|---|---|---|
| `phase` | WifiPhase | current phase | as above |
| `firstJoinAfterSeconds` | uint32 or none | time from boot to the first join | none (`null`) |
| `joinedForSeconds` | uint64 or none | time since the latest join, while joined | none |
| `offlineForSeconds` | uint64 or none | time since the loss, while not joined after a join | none |
| `losses` | uint32 | connection losses since boot | 0 |
| `lastLossSeconds` | uint32 or none | duration of the last completed loss | none |
| `startedBySelfRestart` | bool | this boot followed a Wi-Fi self-restart | — |

Querying the record doesn't change it (FR-017).

## WifiEvent (logged, FR-015)

Returned by `tick()` when something changed, at most one per tick; `src/main.cpp` prints
it. When the setup network closes because the lamp joined (saved network back, or new
network joined), the tick returns `SetupClosed` with its reason, and the **next** tick
returns `Joined`, so both appear in the log in that order (FR-015). Values: `Joined`, `Lost`, `Rejoined` (with outage length), `SetupOpened`,
`SetupClosed` (reason: `TimedOut`, `SavedNetworkBack`, `NewNetworkJoined`),
`NewNetworkFailed`, `SelfRestart`. In code, `WifiEvent` holds `type`, `outageSeconds` and
`closeReason`. An event held back for the next tick (`Joined` after a join-caused close,
`SetupOpened` after `begin()` without a saved network) takes that tick on its own: the tick
returns it and does nothing else. Network name and address are printed by `main.cpp`
from the adapter; the password never is.

## Times (`include/wifi_config.h`)

| Name | Default | Source |
|---|---|---|
| `FIRST_ATTEMPT_MS` | 30 000 | research R4 |
| `RETRY_INTERVAL_MS` | 30 000 | research R3, keeps FR-003 (≤ 2 min) |
| `PORTAL_WINDOW_MS` | 300 000 | owner decision Q1 |
| `SELF_RESTART_MS` | 3 600 000 | owner decision Q3 |

Each can be overridden with `-D` for on-device tests (research R13).
