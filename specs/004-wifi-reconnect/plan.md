# Implementation Plan: Lamp Finds Its Way Back onto Wi-Fi

**Branch**: `feature/004-wifi-reconnect` | **Date**: 2026-12-15 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/004-wifi-reconnect/spec.md`

## Summary

Today a lamp that starts before its router opens the setup network and stays there forever
(finding G1). The setup network also switches off the lamp's attempts to join the saved
network, so the lamp never notices when the router comes back. This feature makes these
changes:

- **Back on its own:** the lamp keeps trying the saved network every 30 s, with no limit,
  at power-on and after any loss while running. It rejoins within 2 minutes of the router
  being back.
- **Bounded setup network:** it opens for 5 minutes, once per power-on, and only if the
  saved network can't be reached at power-on. With no saved network, it stays open until
  the lamp is set up. A connected phone doesn't keep it open, and it never opens
  after the first join or after a self-restart.
- **Lights:** off from power-on until commanded, and unchanged when the connection drops.
- **Last resort:** after 1 hour offline, a lamp whose lights are off restarts itself.
- **Visible:** every Wi-Fi state change is logged on the serial output, and a new read-only
  `GET /wifi/status` shows the connection history since start.

Technical approach (see [research.md](research.md)):

- A new core state machine `WifiSupervisor` (`lib/WifiSupervisor/`) owns every rule and
  time. `loop()` calls its non-blocking `tick()`. It is natively tested with a fake clock.
- WiFiManager stays, but behind an adapter and in non-blocking mode, with its own timeout
  switched off.
- The adapter works around two WiFiManager behaviors, both found by reading its source:
  - The portal switches the station off. The adapter switches it back on (research R1, R3).
  - A new network entered in the portal is saved before WiFiManager tries to join it. The
    adapter writes the old network back if the join fails (research R6).
- An RTC-memory marker tells a self-restart apart from a power-on (research R7).

## Technical Context

**Language/Version**: C++17 (firmware and native tests). Arduino framework for ESP8266
core 3.1.2 (`framework-arduinoespressif8266` 3.30102.0).

**Primary Dependencies**: WiFiManager, pinned exactly to `tzapu/WiFiManager@2.0.17` in PR 3
(today `^2.0.17`; research R6a),
ESP8266WiFi, ESP8266mDNS (LEAmDNS), ESP8266WebServer. No new library.

**Storage**: the saved network stays in the SDK's flash area, as today. A restart-reason
marker goes in RTC user memory, which survives a software restart but not a power cut.
Everything else is in RAM and starts fresh at boot (FR-016).

**Testing**: GoogleTest/GoogleMock in `pio test -e native`, with `StrictMock` contract
doubles and a fake `IClock`. On-device checks per [quickstart.md](quickstart.md).

**Target Platform**: NodeMCU v2 (ESP8266, 80 KB RAM, 4 MB flash).

**Project Type**: embedded firmware with a small HTTP API.

**Performance Goals**:

- Rejoin ≤ 2 min after the network is back (FR-003). The design allows a 30 s retry plus
  under 10 s to join. Stated exception: while a device is on the setup network, ≤ 2 min
  after it closes (FR-003, research R3).
- Setup network open ≤ 5 min per window, connected device or not (FR-006, FR-008).

**Constraints**:

- **`tick()` never blocks (Principle VIII)**, with one documented exception: when the owner
  submits a network in the setup portal, WiFiManager blocks for ≤ 22 s. This happens only
  before the first join, when the lamp serves nothing else (research R5).
- Overflow-safe interval arithmetic. Ages in seconds come from a 64-bit uptime, as in
  `OtaUpdater`.
- The setup portal and `LightWebServer` both use port 80. The portal opens only before the
  first join (invariant, research R5), and the web server and mDNS start at the first join.
- No Arduino `String` in core logic. The `/wifi/status` buffer is `static` and sized by a
  test that pins the longest reply.
- The image must fit the OTA budget. The size is reported in every PR (about 494 KB of
  1,044 KB after 002).

**Scale/Scope**: one lamp, one owner.

- New: 3 contracts (`IWifiStation`, `ISetupPortal`, `IRestartControl`), 1 core module
  (`WifiSupervisor`), 1 pure formatter (`WifiStatusJson`), 3 adapters, and
  `include/wifi_config.h`.
- Moved: `IClock` (to `lib/Hal/IClock.h`).
- Changed: `src/main.cpp`, `LightWebServer`, README.
- An estimated 40–60 new native tests.

No NEEDS CLARIFICATION items remain. Owner decisions Q1–Q3 (spec) and research R1–R13
settled them.

## Constitution Check

*GATE: checked before Phase 0, re-checked after Phase 1 design (below).*

| Principle | How the plan complies | Gate |
|---|---|---|
| I. Platform abstraction | All rules and times are in the core `WifiSupervisor`. WiFiManager, the SDK station, RTC memory and `ESP.restart()` are reached only through the three new contracts. Adapters are built in `src/main.cpp` and injected by reference. | Pass |
| II. Explicit failure behavior | The spec's failure table covers normal, degraded, unavailable and invalid states for the Wi-Fi, the setup network, the lights, the self-restart marker and the status reply. Each state has a log event, and the history after the fact is in `/wifi/status`. Undetectable cases are stated: a wrong password looks like a router that is off, and the pin level before `setup()` can't be controlled (research R8). The lights state is the commanded state. | Pass |
| III. Recoverable field updates | This feature changes Wi-Fi provisioning and startup, so the release needs the full update cycle on a lamp (quickstart §6), done after a power cycle with the router off. Size is reported in every PR. A lamp that never rejoins can't be fixed over the air, which is why the 30 s retry doesn't rely on the SDK alone (research R3). | Pass, needs the on-device check |
| IV. Network exposure | The open setup network is a documented known limitation; this feature narrows its exposure to 5 minutes per power-on. One new read-only endpoint, `/wifi/status`: no secrets, no network name, changes no state, documented in the help text and README. The password is never logged: WiFiManager's debug output is off, and the adapter's RAM copy of the old network is never printed. | Pass |
| V. Incremental change | Five PRs, each test-first and each leaving `develop` releasable (trajectory below). The `IClock` move is its own refactor commit. PR 1 is the spec branch `feature/004-wifi-reconnect` and brings the spec documents along; later PRs use `feature/004-wifi-reconnect-<part>`. | Pass |
| VI. Tests and gates | All decision rules of FR-001 to FR-017 run natively with a fake clock and `StrictMock`s. Adapter behavior (FR-009 restore or erase, FR-010, FR-013 pause, FR-015 output) is verified on the lamp. Each adapter has a verification record (below). | Pass |
| VII. Labeled evidence | Every PR states native tests, firmware build, board upload and on-device steps, run or not run. README: endpoint, Wi-Fi behavior, known limitations. | Pass |
| VIII. Timing discipline | `tick()` doesn't block. The one bounded block (≤ 22 s, before the first join) is documented. Intervals are wrap-safe. No `delay()` is added; the existing `delay(3000)` restart path goes away. | Pass |
| IX. Simplicity | Three small contracts, each with one job. `WifiSupervisor` decides, the adapters act, and `main.cpp` logs the events (no observer framework). `IClock` moves to `lib/Hal/` so the two core modules don't depend on each other. | Pass |

### Adapter verification records (Principle VI)

| Adapter | Change | Verification |
|---|---|---|
| `Esp8266WifiStation` (new) | `WiFi.begin()` without arguments, `isConnected()` | Not natively testable (SDK). On-device: quickstart §2, §5. Unverified until then. |
| `Esp8266SetupPortal` (new) | WiFiManager in non-blocking mode; station back on after `open()` only if a network is saved; old network restored, or the failed details erased on a lamp never set up, after a failed save | Not natively testable (WiFiManager). On-device: quickstart §3, §4 (R3 risk), §7. Unverified until then. |
| `Esp8266RestartControl` (new) | RTC marker plus reset reason; `ESP.restart()` | Not natively testable. On-device: quickstart §5 steps 3–4, and §2 (a power-on is never taken for a self-restart). |
| `RelayController` | `begin()` called first in `setup()` (call order only) | Existing native tests unchanged. On-device: quickstart §2 step 4. |
| `LightWebServer` | Route `/wifi/status`, help text; starts at the first join | JSON comes from the pure `WifiStatusJson` formatter, natively tested. On-device: quickstart §8. |
| `src/main.cpp` | Wiring; `initializeNetwork()` replaced by the supervisor; event logging | Firmware build, then on-device quickstart §2–§8. |

## Trajectory

Five feature PRs into `develop`, then one release. Each PR starts with tests that fail for
the intended reason, keeps all existing tests green, and leaves `develop` releasable on its
own. PR 1 can merge on its own; PRs 2 and 3 together deliver G1.

```text
PR 1: Groundwork ──> PR 2: WifiSupervisor core ──> PR 3: Adapters + wiring ──> PR 4: Self-restart ──> PR 5: /wifi/status ──> Release
      (FR-010)          (US1-US3 rules, native)        (US1-US3 on device)        (FR-012)                (US4)                (#minor)
```

### PR 1: Groundwork (lights off from power-on)

- Refactor commit: move `IClock` to `lib/Hal/IClock.h`; `OtaDependencies.h` includes it.
  No behavior change.
- `relay.begin()` moves to the start of `setup()` (FR-010).
- `include/wifi_config.h` with the four times, each overridable with `-D` (research R13).
- The spec documents (`specs/004-wifi-reconnect/`) travel with this PR; its branch is
  `feature/004-wifi-reconnect`.
- Evidence: native tests, release build; on-device, with the router off, the relay stays off
  during today's blocking wait (task T007; the quickstart steps describe the new behavior).

### PR 2: `WifiSupervisor` core (rules of User Stories 1–3, natively only)

- Contracts `IWifiStation` and `ISetupPortal`, plus their mocks.
- State machine, phases and transitions per [data-model.md](data-model.md) (without the
  self-restart, which comes in PR 4); `WifiEvent`; the `ConnectionRecord` counters.
- Tests:
  - Every transition, with the boundary times (29.9 s versus 30 s, 5 min, 2 min rejoin).
  - Clock wrap-around.
  - Invariants: the setup network never opens after the first join; the lights are never
    switched.
  - A connected device doesn't extend the window; a failed save restarts the window.
- Not wired in `main.cpp` yet, so the firmware behaves as before. Evidence: native tests,
  release build.

### PR 3: Adapters and wiring (User Stories 1–3 on the lamp)

- `Esp8266WifiStation` and `Esp8266SetupPortal`, including the R3 and R6 workarounds,
  `setDisableConfigPortal(false)` (R6) and `WiFi.persistent(false)` at start (R6b).
- `platformio.ini`: pin `tzapu/WiFiManager@2.0.17` (R6a).
- `main.cpp`:
  - The supervisor replaces `autoConnect()` and the unreachable restart branch.
  - `webServer.begin()` and mDNS start at the first join.
  - Events are logged with the network name and address.
- README: Wi-Fi behavior, the setup network as a known limitation, and the pin level before
  `setup()`.
- Evidence: native tests, release build with size, board upload, and on-device quickstart
  §2 steps 1–4, §3, §4, §5 steps 1–2, and §7 (serial log), with the release times (one run
  per case). `/wifi/status` doesn't exist yet; its checks come with PR 5.
  This is the PR where the R3 risk is settled.

### PR 4: Self-restart as a last resort (FR-012)

- Contract `IRestartControl` and its mock; `IRestartControl&` and `const ILightState&` join the
  supervisor's constructor now, when they are first needed (Principle IX). The supervisor gains:
  - The 1-hour rule, only with the lights off.
  - The `Searching` start after a self-restart, without a setup window.
  - Counting time offline from the loss, or from boot after a self-restart.
- Adapter `Esp8266RestartControl` (research R7).
- Tests:
  - Lights on: never restarts.
  - Lights off at 59:59 versus 60:00, counted from boot before the first join and from
    the loss after it.
  - A rejoin resets the offline count.
  - No restart in `SetupWindow` or `SetupOnly`.
- Evidence: native tests, build, on-device quickstart §2 step 5 and §5 steps 3–4 from the
  serial log (including the start-up line "started by self-restart"), with the release
  times (one run per case; about 5 hours of waiting).

### PR 5: `/wifi/status` (User Story 4)

- Pure formatter `lib/WifiStatusJson/`, with tests that pin the reply, `null` handling and
  the longest reply. A `static` buffer.
- Route and help text in `LightWebServer`; README endpoint list.
- Evidence: native tests, build, on-device quickstart §8 (status values, two losses in one
  boot) and §7 (no secrets in the reply).

### Release

- Release PR `develop` → `main` with `#minor`.
- It records the on-device check of the candidate firmware, including quickstart §6: the
  full update cycle after a power cycle with the router off (Safety and Release
  Constraints).
- The back-merge `main` → `develop` follows.
- Afterwards, update finding G1 in `feature_backlog/repo_constitution_analysis_2026-12-12.md`.
  That file is untracked and the owner's, so only on request.

**Why this order:**

- PR 1 is small, carries little risk, and closes the "relay state at power-on" gap.
- PR 2 puts all the logic under test before any hardware behavior changes.
- PR 3 is the risky step, where the WiFiManager workarounds meet real hardware. It comes
  early enough to switch to the R3 fallback if needed.
- PRs 4 and 5 are independent of each other, and either can be postponed.

**Optional earlier release:** after PR 3, `develop` already fixes G1. The owner can release
then, and add PRs 4–5 in a later release.

## Project Structure

### Documentation (this feature)

```text
specs/004-wifi-reconnect/
├── plan.md              # This file
├── research.md          # Phase 0: R1–R13
├── data-model.md        # Phase 1: phases, transitions, record, events, times
├── quickstart.md        # Phase 1: host and on-device validation
├── contracts/
│   ├── core-boundaries.md   # IWifiStation, ISetupPortal, IRestartControl, WifiSupervisor
│   └── wifi-status.md       # GET /wifi/status
├── checklists/requirements.md
└── tasks.md             # Phase 2 (/speckit-tasks; not created here)
```

### Source Code (repository root)

```text
include/
└── wifi_config.h                 # new: the four times (PR 1)
lib/
├── Hal/
│   ├── IClock.h                  # moved from OtaDependencies.h (PR 1)
│   └── ILightState.h             # unchanged, now also used by WifiSupervisor
├── OtaUpdater/OtaDependencies.h  # includes IClock.h (PR 1)
├── WifiSupervisor/               # new core (PR 2, PR 4)
│   ├── WifiDependencies.h        #   IWifiStation, ISetupPortal, IRestartControl
│   ├── WifiSupervisor.h/.cpp
├── WifiStatusJson/               # new pure formatter (PR 5)
├── Esp8266Wifi/                  # new adapters (PR 3, PR 4)
│   ├── Esp8266WifiStation.h/.cpp
│   ├── Esp8266SetupPortal.h/.cpp
│   └── Esp8266RestartControl.h/.cpp
└── LightWebServer/               # route + help text (PR 5)
src/main.cpp                      # wiring (PR 1, PR 3, PR 4)
test/
├── mocks/                        # MockWifiStation, MockSetupPortal, MockRestartControl
├── test_wifi_supervisor/         # PR 2, PR 4
└── test_wifi_status_json/        # PR 5
```

**Structure Decision**: this follows the existing layering in CLAUDE.md, with contracts and
core logic in `lib/`, adapters in their own `lib/Esp8266*` folder, and composition in
`src/main.cpp`. `lib/Esp8266Wifi/` is separate from `lib/Esp8266Ota/` because the two
adapter sets serve different core modules.

## Post-design Constitution Re-check

The design artifacts ([data-model.md](data-model.md), [contracts/](contracts/),
[quickstart.md](quickstart.md)) introduce no violation:

- The contracts carry no Arduino types, and none of them exposes the network password or
  name.
- Every spec failure state maps to a phase plus a log event, and the history after the
  fact is in `/wifi/status`.
- The only new endpoint is read-only and documented.
- Every adapter has a verification route. Two library behaviors (R1, R6) come from reading
  the source and are marked unverified until the quickstart steps run.
- The one bounded block (≤ 22 s while a submitted network is tried) is documented and only
  possible before the first join.

Open risk, not a violation: in AP+STA mode the setup network may be unstable (research
R3). The fallback is an adapter-only change, and the decision falls in PR 3.

## Complexity Tracking

No violations to justify.
