---
description: "Task list for feature 004: lamp finds its way back onto Wi-Fi"
---

# Tasks: Lamp Finds Its Way Back onto Wi-Fi

**Input**: Design documents from `specs/004-wifi-reconnect/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md),
[data-model.md](data-model.md), [contracts/](contracts/), [quickstart.md](quickstart.md)

**Tests**: Required. Constitution Principle VI: core logic is test-first. Each test task
comes before its implementation task and must **fail for the intended reason**: a wrong
value or a missing call, not a compile error. Where a test needs new types, an earlier
task declares them without logic.

**Organization**: Tasks are grouped by user story. The core rules of User Stories 1–3
are written natively first (PR 2). The hardware adapters for all three come together in
PR 3, because they share one adapter per boundary. The phases follow the PR trajectory in
[plan.md](plan.md#trajectory):

| PR | Phases |
|---|---|
| PR 1 | Setup + Foundational part A (groundwork, FR-010) |
| PR 2 | Foundational part B + US1, US2, US3 core rules (natively only) |
| PR 3 | Adapters and wiring (US1–US3 on the lamp) |
| PR 4 | US3 part B: self-restart (FR-012) |
| PR 5 | US4: `/wifi/status` |
| Release | Release and close |

## Format: `[ID] [P?] [Story] Description`

- **[P]**: can run in parallel (different files, no dependency on an unfinished task).
- **[Story]**: the user story from spec.md (US1–US4).

## Conventions for every task

- **Test runs:** run `pio test -e native` after each task, or one suite with
  `-f test_wifi_supervisor`. Trust the exit status, and keep runs free of
  `GMOCK WARNING` (CLAUDE.md).
- **Code style:** Allman braces, 4-space indents, `#pragma once`, `I` prefix for
  interfaces, `_` prefix for members. Dependencies are injected as references that the
  class doesn't own. Core code (`lib/WifiSupervisor/`, `lib/WifiStatusJson/`) has no
  Arduino headers and no Arduino `String`.
- **Times:** all interval math is wrap-safe `uint32_t` subtraction on `IClock::millis()`.
  Ages reported in seconds come from a 64-bit uptime, accumulated as in
  `OtaUpdater::updateUptime()` (`lib/OtaUpdater/OtaUpdater.h`).
- **Line endings:** before editing a file with CRLF line endings, convert it to LF.
  Stage only the intended files, and check with `git diff --ignore-cr-at-eol`.
- **Commits:** small Conventional Commits. A `refactor:` commit never contains a behavior
  change (Principle V).
- **PRs:** PR 1 is the spec branch `feature/004-wifi-reconnect` and carries the spec
  documents in `specs/004-wifi-reconnect/`. PRs 2–5 each get their own branch from an
  up-to-date `develop`: `feature/004-wifi-reconnect-core`, `-adapters`, `-restart` and
  `-status`. Every PR targets `develop`, with the evidence template
  from CONTRIBUTING.md. The owner merges; Claude never does.
- **Evidence sizes:** every evidence task records the flash and RAM figures that
  `pio run -e nodemcuv2-release` prints, and their change against T001 (Principles III,
  VIII).
- **Secrets:** no task prints, stores in a test, or reports the Wi-Fi password
  (Principle IV).

---

## Phase 1: Setup

**Purpose**: Know the starting point the PRs are measured against.

- [X] T001 Rebase the spec branch `feature/004-wifi-reconnect` onto the current `develop`; it becomes PR 1 and carries `specs/004-wifi-reconnect/` (commit the spec documents first, as `docs:`). Run `pio test -e native` and `pio run -e nodemcuv2-release` (environments in `platformio.ini`), and note the number of tests, the image size and the RAM use, for the PR 1 description.
  - Result (2026-12-15): branch already on `develop` (`ac1744b`); 226 native tests pass; release build flash 499,001 bytes, RAM 34,692 bytes.

---

## Phase 2: Foundational

### Part A: groundwork (PR 1)

**Purpose**: Shared clock contract, shared test fakes, the times, and lights off from power-on. No change to Wi-Fi behavior yet.

- [X] T002 Move `IClock` from `lib/OtaUpdater/OtaDependencies.h` to the new `lib/Hal/IClock.h`, and include it from `OtaDependencies.h`. No other change. All tests pass and the release build succeeds. Commit as `refactor:` (research R11).
- [X] T003 [P] Move `FakeClock` and `FakeLightState` from `test/mocks/MockOtaDependencies.h` to the new `test/mocks/HalFakes.h`, and include it from `MockOtaDependencies.h`. Commit as `refactor:` (test-only).
- [X] T004 [P] Create `include/wifi_config.h` with namespace `WifiConfig` and the four times from data-model.md "Times" (`Times.FIRST_ATTEMPT_MS`, `Times.RETRY_INTERVAL_MS`, `Times.PORTAL_WINDOW_MS`, `Times.SELF_RESTART_MS`) as `constexpr uint32_t`. Each one takes its value from an optional `-D WIFI_<NAME>` macro if that is defined, with an `#ifndef` default (research R13). Add a comment that points to the spec decisions Q1 and Q3. No user yet.
- [X] T005 In `src/main.cpp`, move `relay.begin()` to the first line of `setup()`, before `initializeNetwork()` (FR-010, research R8). Add a comment that the lights are off from power-on until a command, and that the pin level before `setup()` is the hardware's.
- [X] T006 README: under known limitations, add the pin level between power-on and `setup()` (research R8). Under the endpoints, add that the setup network `FairyLight-Setup` is open, without a password (spec "Network exposure"). Keep both labeled as current behavior.
- [X] T007 PR 1 evidence, per [quickstart.md](quickstart.md):
  - native tests and release build, with sizes against T001;
  - board upload;
  - on-device: with the router off, power the lamp: the relay stays off during today's blocking wait in the setup network (FR-010). Watch for a click at power-on (research R8).

  Partly done (2026-12-16, `develop` 84b63d7 flashed over USB as release build `0.5.0`, serial log at 115200; lamp started by power-on or reset over USB (labeled)): power-on (USB unplugged and plugged in): lights off from power-on and stayed off while waiting for Wi-Fi (owner observed). Open: whether the relay clicks in the first fraction of a second after plugging in.

  Done (2026-12-21, `feature/004-wifi-reconnect-followup` bcecf87 flashed over USB as release build `0.5.0`): power-on (USB unplugged for 5 s and plugged in, lights off before): no click and no flash of the lights at power-on (owner observed); `/wifi/status` afterwards: joined 3 s after the start.

  Open the PR to `develop` with `gh pr create --base develop --draft`, and report it to the owner. Done: PR #70, merged 2026-12-16.

### Part B: contracts and supervisor skeleton (PR 2)

**Purpose**: Types the US1–US3 tests compile against. No logic.

- [X] T008 Create `lib/WifiSupervisor/WifiDependencies.h` with `IWifiStation`, `ISetupPortal` (with `enum class PortalResult { Idle, NewNetworkJoined, NewNetworkFailed }`) as in contracts/core-boundaries.md. Leave out `IRestartControl` (PR 4). Plain C++, no Arduino headers.
- [X] T009 [P] Create `test/mocks/MockWifiDependencies.h` with `MockWifiStation` and `MockSetupPortal` (GoogleMock `MOCK_METHOD`s), used as `StrictMock`. Add a short comment on each method saying which contract semantics the tests must respect (for example, `tryJoin()` returns at once).
- [X] T010 Create `lib/WifiSupervisor/WifiSupervisor.h/.cpp` with these types:
  - `enum class WifiPhase`, per data-model.md `WifiPhase`;
  - `enum class WifiEventType`, and `struct WifiEvent { WifiEventType type; uint32_t outageSeconds; }` with the values from data-model.md "WifiEvent", minus `SelfRestart` (one event per tick; the order rule is in data-model.md "WifiEvent");
  - `struct ConnectionRecord`, with the fields from data-model.md `ConnectionRecord` (`ConnectionRecord.phase`, `ConnectionRecord.firstJoinAfterSeconds`, `ConnectionRecord.joinedForSeconds`, `ConnectionRecord.offlineForSeconds`, `ConnectionRecord.losses`, `ConnectionRecord.lastLossSeconds`, `ConnectionRecord.startedBySelfRestart`). An "or none" field is represented as a `bool has…` flag plus the value;
  - `struct WifiTimes`, with the four data-model.md `Times` values.

  The class `WifiSupervisor` gets the constructor `(IWifiStation&, ISetupPortal&, const IClock&, WifiTimes)` (`IRestartControl&` and `const ILightState&` join in T039, research note in contracts/core-boundaries.md) and the stub methods `begin()`, `tick()`, `joinedOnce()` and `record()` from contracts/core-boundaries.md. The stubs do nothing and return defaults.
- [X] T011 Create `test/test_wifi_supervisor/test_wifi_supervisor.cpp` with a fixture holding the `StrictMock`s, `FakeClock` and short test times. Add one smoke test that constructs the supervisor. `pio test -e native -f test_wifi_supervisor` passes.

**Checkpoint**: The foundation is ready. US1–US3 core rules can start.

---

## Phase 3: User Story 1: after a power cut the lamp comes back on its own (P1) 🎯 MVP, PR 2

**Goal**: With a saved network, the lamp joins at power-on, and if it can't, keeps trying every `RETRY_INTERVAL_MS` until it joins, however late the router comes back.

**Independent Test**: In the native suite: start with a saved network that never joins, advance the fake clock for hours, then let it join: `Joined` within one retry interval. On the lamp: quickstart §2 steps 1–3 (after PR 3).

### Tests (write first; they must fail)

- [X] T012 [US1] In `test/test_wifi_supervisor/test_wifi_supervisor.cpp`, write tests for the start and first attempt (data-model.md transitions, `WifiPhase.FirstAttempt`):
  - With a saved network, `begin()` calls `tryJoin()` once and the phase is `FirstAttempt`.
  - Joined before `FIRST_ATTEMPT_MS`: `tick()` returns `Joined`, the phase is `Joined`, `joinedOnce()` is true, and the portal is never opened.
  - At `FIRST_ATTEMPT_MS - 1` the phase is still `FirstAttempt`. At `FIRST_ATTEMPT_MS` it leaves `FirstAttempt`; the setup network itself is tested in US2, so here only expect `open()` once.
- [X] T013 [US1] In `test/test_wifi_supervisor/test_wifi_supervisor.cpp`, tests for the retries (FR-002, FR-003, `WifiPhase.Searching`):
  - In `Searching`, `tryJoin()` is called exactly once per `RETRY_INTERVAL_MS`, also across a `millis()` wrap-around (start the fake clock at `0xFFFFFFFF - 10000`).
  - There is no upper limit: after 48 simulated hours, calls are still made.
  - A join in `Searching` returns `Joined` within one tick and stops the calls.
- [X] T014 [US1] In `test/test_wifi_supervisor/test_wifi_supervisor.cpp`, tests for the record after the first join (`ConnectionRecord.firstJoinAfterSeconds`, `ConnectionRecord.joinedForSeconds`, `ConnectionRecord.losses`):
  - Joined 42 s after `begin()`: `firstJoinAfterSeconds` is 42, `losses` 0.
  - `joinedForSeconds` grows with the clock, including past 49.7 days (64-bit uptime).
  - Calling `record()` repeatedly changes nothing (FR-017).
- [X] T015 [US1] Invariant test in `test/test_wifi_supervisor/test_wifi_supervisor.cpp`: once `joinedOnce()` is true, `open()` is never called again, whatever happens later (losses, hours offline). Use the StrictMock to fail on any `open()` (research R5).

### Implementation

- [X] T016 [US1] Implement `begin()` (with a saved network) and the phases `FirstAttempt`, `Searching` and `Joined`, with the 64-bit uptime and the retry timer, in `lib/WifiSupervisor/WifiSupervisor.cpp`, until T012–T015 pass. Fills data-model.md `ConnectionRecord.phase`, `ConnectionRecord.firstJoinAfterSeconds` and `ConnectionRecord.joinedForSeconds`. Keep `tick()` free of loops and allocation (Principle VIII).

**Checkpoint**: The US1 rules are complete natively.

---

## Phase 4: User Story 2: the setup network is there when needed, not forever (P1), PR 2

**Goal**: The setup network opens for 5 minutes once per power-on when the saved network can't be reached. It stays open without limit when no network is saved. A connected device never extends it, and a failed new network keeps the old one and restarts the window.

**Independent Test**: In the native suite: no saved network gives `SetupOnly` with no close; a saved network that is unreachable gives exactly one open, a close at `PORTAL_WINDOW_MS`, and no reopen. On the lamp: quickstart §3 (after PR 3).

### Tests (write first; they must fail)

- [X] T017 [US2] In `test/test_wifi_supervisor/test_wifi_supervisor.cpp`, tests for no saved network (FR-005, `WifiPhase.SetupOnly`):
  - `begin()` opens the setup network at once, and `tryJoin()` is never called.
  - After 24 simulated hours it is still open: no `close()` call.
  - `process()` returning `NewNetworkJoined` closes the portal and gives `SetupClosed` (reason `NewNetworkJoined`); the next tick gives `Joined`, and `joinedOnce()` is true (data-model.md "WifiEvent" order).
  - `NewNetworkFailed` keeps the portal open and the phase `SetupOnly`.
- [X] T018 [US2] In `test/test_wifi_supervisor/test_wifi_supervisor.cpp`, tests for the setup window (FR-006, FR-007, `WifiPhase.SetupWindow`, `Times.PORTAL_WINDOW_MS`):
  - After the first attempt, `open()` is called once and the event is `SetupOpened`.
  - `process()` is called on every tick while it is open.
  - At `PORTAL_WINDOW_MS - 1` it is still open. At `PORTAL_WINDOW_MS`: `close()`, the event `SetupClosed` with reason `TimedOut`, and the phase `Searching`.
  - Never a second `open()`, even after 10 more windows' worth of time.
- [X] T019 [US2] In `test/test_wifi_supervisor/test_wifi_supervisor.cpp`, tests for the saved network during the window (FR-008, research R3):
  - The saved network joins while the setup network is open: `close()`, the event `SetupClosed` with reason `SavedNetworkBack`; the next tick gives `Joined`, and the phase is `Joined`.
  - `hasClient()` true pauses the `tryJoin()` kicks but doesn't delay the close at `PORTAL_WINDOW_MS`.
  - With `hasClient()` true and the station joined, it still closes and goes to `Joined`.
- [X] T020 [US2] In `test/test_wifi_supervisor/test_wifi_supervisor.cpp`, tests for submitted details (FR-009):
  - `NewNetworkJoined` in `SetupWindow` closes the portal and gives `SetupClosed` (reason `NewNetworkJoined`), then `Joined` on the next tick.
  - `NewNetworkFailed` gives the event `NewNetworkFailed` and restarts the window: the close moves to `PORTAL_WINDOW_MS` after the failure. The portal is not reopened, it simply stays open.

### Implementation

- [X] T021 [US2] Implement `SetupOnly` and `SetupWindow`, with their transitions and the `WifiEvent` values and their order (data-model.md "WifiEvent"), in `lib/WifiSupervisor/WifiSupervisor.cpp`, until T017–T020 pass and T012–T015 still pass.

**Checkpoint**: The US2 rules are complete natively.

---

## Phase 5: User Story 3, part A: a dropped connection heals itself (P1), PR 2

**Goal**: A loss while running leaves the lights alone and never opens the setup network. The lamp retries until it rejoins, and counts the loss.

**Independent Test**: In the native suite: joined → station drops → `Lost`, kicks every interval, no `open()`, lights never touched → rejoin gives `Rejoined` with the outage length. On the lamp: quickstart §5 steps 1–2 (after PR 3).

### Tests (write first; they must fail)

- [X] T022 [US3] In `test/test_wifi_supervisor/test_wifi_supervisor.cpp`, tests for loss and rejoin (FR-011, `WifiPhase.Lost`, `ConnectionRecord.losses`, `ConnectionRecord.lastLossSeconds`, `ConnectionRecord.offlineForSeconds`):
  - Joined, then `isJoined()` false: the event `Lost`, the phase `Lost`, `losses` 1, and `offlineForSeconds` counting.
  - In `Lost`, `tryJoin()` once per `RETRY_INTERVAL_MS`, and never `open()`.
  - A rejoin after 600 s gives the event `Rejoined` with `outageSeconds` 600, the phase `Joined`, `lastLossSeconds` 600, and `joinedForSeconds` restarting from 0.
  - Two losses give `losses` 2, and `lastLossSeconds` is the second one's.
- [X] T023 [US3] Test in `test/test_wifi_supervisor/test_wifi_supervisor.cpp` that a full loss-and-rejoin cycle makes no call other than the expected `IWifiStation` and `ISetupPortal` ones (StrictMocks). Note in a comment that the supervisor has no way to switch the lights: the relay is not among its dependencies, and from T039 on it only reads `ILightState` (FR-011).
- [X] T024 [US3] Test in `test/test_wifi_supervisor/test_wifi_supervisor.cpp` for a loss of one tick (a brief drop): it is counted as a loss (spec edge case "Brief drop").

### Implementation

- [X] T025 [US3] Implement `Lost` and the loss bookkeeping in `lib/WifiSupervisor/WifiSupervisor.cpp`, until T022–T024 pass and all earlier tests still pass. Fills data-model.md `ConnectionRecord.losses`, `ConnectionRecord.lastLossSeconds` and `ConnectionRecord.offlineForSeconds`.
- [X] T026 PR 2 evidence (no `src/main.cpp` change in this PR): native tests (count against T001), release build with sizes. The supervisor is not wired yet, so the firmware is unchanged: say so, and state that no board upload or on-device check applies. Open the PR to `develop` and report it to the owner. Done: PR #71, merged 2026-12-16.

**Checkpoint**: The core rules for US1–US3 are on `develop`, natively tested, and unused.

---

## Phase 6: Adapters and wiring: US1–US3 on the lamp, PR 3

**Purpose**: Real hardware behind the contracts. This is the riskiest step: it is where the WiFiManager workarounds (research R1, R3, R6) meet real hardware.

- [X] T027 [P] [US1] Create `lib/Esp8266Wifi/Esp8266WifiStation.h/.cpp` implementing `IWifiStation` (contracts/core-boundaries.md):
  - `hasSavedNetwork()` checks for a non-empty saved SSID (the SDK's saved config, `wifi_station_get_config_default`), without logging it;
  - `tryJoin()` is `WiFi.begin()` without arguments, and doesn't write to flash;
  - `isJoined()` is `WiFi.isConnected()`;
  - at construction: `WiFi.persistent(false)` (research R6b, no accidental flash writes) and `WiFi.setAutoReconnect(true)`.

  Add the header comment "verification: on-device, quickstart §2 and §5; unverified until then".
- [X] T028 [P] [US2] Create `lib/Esp8266Wifi/Esp8266SetupPortal.h/.cpp` implementing `ISetupPortal` with a member `WiFiManager`:
  - setup: `setConfigPortalBlocking(false)`, `setConfigPortalTimeout(0)`, `setSaveConnectTimeout(20)`, `setBreakAfterConfig(true)`, **`setDisableConfigPortal(false)`** (so a failed save doesn't shut the portal, research R6), `setDebugOutput(false)`, and a save callback;
  - `open()` calls `startConfigPortal("FairyLight-Setup")`, then, **only if a network is saved**, switches the station back on and calls `WiFi.begin()` (research R1, R3; no search on a lamp never set up);
  - `close()` is `stopConfigPortal()`;
  - `hasClient()` is `WiFi.softAPgetStationNum() > 0`;
  - `process()` returns `NewNetworkJoined` or `NewNetworkFailed`, the latter after restoring the old details (research R6).

  Record the ≤ 22 s blocking bound in a comment (research R5, FR-013 exception). In `platformio.ini`, pin `tzapu/WiFiManager@2.0.17` exactly in `env:nodemcuv2-base` (research R6a).
- [X] T029 [US2] In `lib/Esp8266Wifi/Esp8266SetupPortal.cpp`, implement the old-network restore of research R6:
  - read the saved SSID and password into private members once, at construction or before the first `open()`;
  - on a failed save, write them back with `WiFi.persistent(true); WiFi.begin(old…); WiFi.persistent(false)`;
  - with no old details (a lamp never set up), erase the failed details: `WiFi.persistent(true); WiFi.disconnect(true); WiFi.persistent(false)`, so the lamp stays "not set up" (FR-005, FR-009);
  - never print them; zero the buffers in the destructor.
- [X] T030 [US1] Rewrite the composition in `src/main.cpp`:
  - construct `Esp8266WifiStation`, `Esp8266SetupPortal` and `WifiSupervisor`, with `WifiTimes` from `include/wifi_config.h`;
  - remove `initializeNetwork()`, `autoConnect()` and the unreachable restart branch with `delay(3000)`;
  - in `setup()`: `Serial.begin`, `relay.begin()`, `supervisor.begin()`;
  - in `loop()`: `supervisor.tick()`. On the first `joinedOnce()`, call `wallClock.begin()`, `webServer.begin()` and `mdns.begin("esp8266", WiFi.localIP())` once, in that order (research R5, R9);
  - keep `webServer.handleClient()`, `mdns.update()` and `otaUpdater.tick()` running only after the first join.
- [X] T031 [US3] In `src/main.cpp`, log each `WifiEvent` on the serial output (FR-015):
  - for `Joined` and `Rejoined`, the network name and IP address, plus the outage length for `Rejoined`;
  - for `SetupClosed`, its reason;
  - never the password.

  Use `Serial.printf` with fixed text (no `String` concatenation).
- [X] T032 Firmware builds of `src/main.cpp` and `lib/Esp8266Wifi/`: `pio run -e nodemcuv2-release`, and a debug build with short times (`PLATFORMIO_BUILD_FLAGS` command in the quickstart prerequisites). Fix warnings. Record sizes against T001.
- [X] T033 [US1] On-device, [quickstart.md](quickstart.md): §2 steps 1–4 (power-on paths), release build, one run per step (router back after 2 and 15 min) (SC-001).

  Partly done (2026-12-16, `develop` 84b63d7 flashed over USB as release build `0.5.0`, serial log at 115200; lamp started by power-on or reset over USB (labeled)):
    - §2 step 1: passed: `Joined` 0.4 s after start, no `SetupOpened`; `GET /` 200, lists `/wifi/status`.
    - §2 step 2: passed (power-on, lamp locked out by the FRITZ!Box MAC filter): `SetupOpened` at 31 s; let back in at about 21:28 local, `SetupClosed (SavedNetworkBack)` and `Joined` at 21:29:14 local (< 2 min). `Joined` follows 4.7 s after `SetupClosed` because the first update check holds the loop (pre-existing).
    - §2 step 3: passed (reset over USB, locked out 18 min): `SetupOpened` at 31 s, `SetupClosed (TimedOut)` exactly 5 min later, no second `SetupOpened`; `Joined` within seconds of being let back in.
    - §2 step 4: lights off from power-on (see T007); relay click not yet observed.

  Completed (2026-12-21, `feature/004-wifi-reconnect-followup` bcecf87 (PR #75 plus a start-up line with the chip's reset reason) flashed over USB as release build `0.5.0`, serial log at 115200; restarts by a reset over USB (reset reason `External System`) unless labeled; times UTC):
    - §2 step 4: passed: no click at power-on (see T007).
- [X] T034 [US2] On-device, [quickstart.md](quickstart.md): §3 steps 1–4 (no saved network; wrong password: restore, setup network still there, time to the result ≤ 22 s; connected device doesn't keep the window open; typo on a lamp never set up: details erased, unlimited setup network after replugging) (SC-004, SC-005, FR-009, FR-013).

  Partly done (2026-12-16, `develop` 84b63d7 flashed over USB as release build `0.5.0`, serial log at 115200; lamp started by power-on or reset over USB (labeled)):
    - §3 step 2: passed (saved network unreachable by MAC filter instead of a wrong saved password): wrong password → `NewNetworkFailed` about 11 s after Save (≤ 22 s), setup network stayed open, phone stayed connected; after being let back in the lamp joined with its old, correct details. Found: the new window counted from Save, not from the failure (fixed on `feature/004-wifi-reconnect-followup`).
    - §3 step 3: passed: phone connected without entering anything, setup network closed 5 min after the restarted window began.
    - §3 step 4: partly: flash erased, wrong password → `NewNetworkFailed`; after a reset the setup network opened at once (1.2 s, no first attempt): failed details erased. "Stays beyond 5 min" not shown: see the open finding below.
    - §3 step 1: partly: with no saved network the setup network opened at once; entering the correct details → joined (`/wifi/status` `firstJoinAfterSeconds: 309`). "Stays beyond 5 min, phone not dropped" not shown.
    - **Open finding:** with no saved network and the phone on the setup network, the lamp restarted twice (22:11:52 and 22:13:07 container time), without a crash report; the serial port was found switched to 9600 baud afterwards. Likely a reset of the USB serial chip by the passthrough (usbipd/WSL), not proven. Next: print the reset reason at start-up and repeat §3 step 1.

  Completed (2026-12-21, `feature/004-wifi-reconnect-followup` bcecf87 (PR #75 plus a start-up line with the chip's reset reason) flashed over USB as release build `0.5.0`, serial log at 115200; restarts by a reset over USB (reset reason `External System`) unless labeled; times UTC):
    - §3 step 1: passed: flash erased, `SetupOpened` 1.2 s after the start; phone on the setup network with the page open, nothing entered: no `SetupClosed` and no restart for 9.5 min; correct details entered → `SetupClosed (NewNetworkJoined)`, then `Joined` (`firstJoinAfterSeconds: 570`); phone not dropped.
    - §3 step 2, re-check of the fix (saved network unreachable by MAC filter): `SetupOpened` at 31 s; wrong password → `NewNetworkFailed` at uptime 244.1 s; `SetupClosed (TimedOut)` at 545.1 s, 301.0 s after the failure (the old code counted from Save, about 11 s earlier); let back in → `Joined` with the old, correct details.
    - §3 step 4: passed: flash erased, wrong password → `NewNetworkFailed`; after a reset over USB `SetupOpened` at 1.2 s (failed details erased); phone reconnected, nothing entered: no `SetupClosed` and no restart for 6 min; correct details → `SetupClosed (NewNetworkJoined)`, `Joined`; phone not dropped.
    - Open finding of 2026-12-16: not reproduced in the same situation (§3 step 1, about 10 min with a phone on the setup network). Every start in today's log has reset reason `External System`, caused by the resets over USB. Closed as most likely caused by the USB passthrough; the reset-reason line stays in the log for any later case.
- [X] T035 [US2] On-device: quickstart §4 (the setup network stays stable while the saved network is retried). If a phone is dropped, switch the adapter to the research R3 fallback (station off while `hasClient()`) in `lib/Esp8266Wifi/Esp8266SetupPortal.cpp`, repeat §4, and record the decision in research.md R3.

  Done (2026-12-16, `develop` 84b63d7 flashed over USB as release build `0.5.0`, serial log at 115200; lamp started by power-on or reset over USB (labeled)): phone on `FairyLight-Setup` from opening to close (about 9 min) while the lamp retried its saved network: not dropped. The R3 fallback is not needed.
- [X] T036 [US3] On-device, [quickstart.md](quickstart.md): §5 steps 1–2 (router restart with the lights on, update check while offline) and §7 (no password in the log), all from the serial log; `/wifi/status` comes with PR 5 (SC-002).

  Partly done (2026-12-16, `develop` 84b63d7 flashed over USB as release build `0.5.0`, serial log at 115200; lamp started by power-on or reset over USB (labeled)):
    - §5 step 1: passed (2.4 GHz network renamed in the FRITZ!Box): lights on, `Lost`, lights stayed on (owner observed), `Rejoined … after 687 s` seconds after the network was back; `http://esp8266.local/` answers after the rejoin.
    - §5 step 2 (update check while offline): not run; needs a debug build with a short update interval.
    - §7: passed: the Wi-Fi password appears nowhere in the serial log of all steps (searched for it); `/wifi/status` has no name, address or password.

  Completed (2026-12-21, `feature/004-wifi-reconnect-followup` bcecf87 (PR #75 plus a start-up line with the chip's reset reason) flashed over USB as release build `0.5.0`, serial log at 115200; restarts by a reset over USB (reset reason `External System`) unless labeled; times UTC):
    - §5 step 2: passed (release build with `-D OTA_CHECK_INTERVAL_MS=180000UL -D OTA_RETRY_BASE_MS=180000UL`, labeled; 2.4 GHz network renamed): `Lost` at 12:44:04, lights unchanged; the automatic check at 12:44:23 failed (`connection failed` after 6.7 s), no install; `Rejoined … after 149 s` at 12:46:35; `/ota/status` then: `lastCheck` `fetchFailed` / `connection failed`, `lastInstall` `none`, no waiting update; the retry at 12:47:22 succeeded. Noted: `GET /ota/status` fetches `version.txt` itself (pre-existing, it fills `available`); one sent within a second of the rejoin got 503 (`connection failed`).
    - §7: passed: the Wi-Fi password appears nowhere in the serial log of all of today's steps (searched for it); no line contains "pass", "psk" or "key".
- [X] T037 README:
  - Wi-Fi behavior: the 5-minute setup window per power-on, retries every 30 s, the lights unchanged on loss, how to reconfigure;
  - update the setup-network limitation (now limited to 5 minutes per power-on);
  - label the Wi-Fi behavior as verified on device only for the steps T033–T036 actually ran.
- [X] T038 PR 3 evidence, per [quickstart.md](quickstart.md): native tests, both builds with sizes, board upload, and on-device T033–T036, each labeled. State that OTA was not exercised (that is the release step). Open the PR to `develop` and report it to the owner. Note that `develop` now fixes G1 and could be released before PRs 4–5 (plan, optional earlier release). Done: PR #72, merged 2026-12-16; the on-device checks T033–T036 were completed after the merge (see above, PR #75).

**Checkpoint**: US1–US3 work on the lamp. G1 is fixed on `develop`.

---

## Phase 7: User Story 3, part B: self-restart as a last resort (P1), PR 4

**Goal**: After 1 hour offline with the lights off, the lamp restarts itself and then opens no setup network. With the lights on it never restarts (FR-012, clarification 2026-12-15).

**Independent Test**: In the native suite: lights off and offline for `SELF_RESTART_MS` gives one `restartForWifi()` call; lights on never calls it. On the lamp: quickstart §5 steps 3–4.

### Types

- [X] T039 [US3] Add `IRestartControl` to `lib/WifiSupervisor/WifiDependencies.h` (contracts/core-boundaries.md), `MockRestartControl` to `test/mocks/MockWifiDependencies.h`, and the `SelfRestart` value to `WifiEventType`. Add `IRestartControl&` and `const ILightState&` to the `WifiSupervisor` constructor; add `FakeLightState` to the fixture; in `src/main.cpp` pass `relay` as the `ILightState` and a temporary stub `IRestartControl` class (returns `false`, never restarts), so the build stays green until T044.

### Tests (write first; they must fail)

- [X] T040 [US3] In `test/test_wifi_supervisor/test_wifi_supervisor.cpp`, tests for the rule (FR-012, data-model.md invariants, `Times.SELF_RESTART_MS`):
  - Lost with the lights off: no call at `SELF_RESTART_MS - 1`; at `SELF_RESTART_MS`, that tick returns the `SelfRestart` event and calls nothing; the **next** tick calls `restartForWifi()` once (so `main.cpp` can log before the restart, which never returns).
  - Lights on: no call after 10 × `SELF_RESTART_MS`.
  - A rejoin and a new loss restart the count from the new loss.
- [X] T041 [US3] In `test/test_wifi_supervisor/test_wifi_supervisor.cpp`, tests for the counting before the first join (clarification Q2; US1 scenario 5):
  - With a saved network that is never reached, the count runs from `begin()`. At `SELF_RESTART_MS`, in `Searching` after the window closed: restart.
  - No restart while in `SetupWindow`. With a test time where the window ends after `SELF_RESTART_MS`, the restart comes at the first tick after the window closed.
  - No restart ever in `SetupOnly`.
- [X] T042 [US3] In `test/test_wifi_supervisor/test_wifi_supervisor.cpp`, tests for the start after a self-restart (`ConnectionRecord.startedBySelfRestart`):
  - `startedBySelfRestart()` true: `begin()` goes to `Searching`, `open()` is never called (StrictMock), and `record().startedBySelfRestart` is true.
  - Still offline `SELF_RESTART_MS` after boot: restart again.

### Implementation

- [X] T043 [US3] Implement the rule and the start after a self-restart in `lib/WifiSupervisor/WifiSupervisor.cpp`, until T040–T042 pass and everything else still does. Fills data-model.md `ConnectionRecord.startedBySelfRestart`.
- [X] T044 [P] [US3] Create `lib/Esp8266Wifi/Esp8266RestartControl.h/.cpp` (research R7):
  - read and clear an RTC user memory marker (magic word) at construction, and accept it only if `ESP.getResetInfoPtr()->reason == REASON_SOFT_RESTART`;
  - `restartForWifi()` writes the marker, then calls `ESP.restart()`.

  Add the header comment with the verification route. Replace the stub in `src/main.cpp`, log `SelfRestart` with its reason before the restart (FR-012), and print one start-up line "started by self-restart: yes/no" from `startedBySelfRestart()` (evidence for PR 4 before `/wifi/status` exists).
- [X] T045 [US3] Firmware builds and sizes. On-device, [quickstart.md](quickstart.md): §2 step 5 (router off 2 h from power-on, lights off) and §5 steps 3–4 (2 h with the lights on; 70 min loss with the lights off), release build, one run each, about 5 hours, from the serial log. Also confirm that after a power-on the start-up line says "started by self-restart: no" (SC-001, SC-003, SC-007).

  Done (2026-12-21, `feature/004-wifi-reconnect-followup` bcecf87 flashed over USB as release build `0.5.0` with the release times; RAM 36,344 B, flash 503,481 B; serial log at 115200; times UTC):
    - §2 step 5: passed (start by a reset over USB while the lamp was locked out by the FRITZ!Box MAC filter, lights off): `SetupOpened` at 31 s, `SetupClosed (TimedOut)` 5 min later; `SelfRestart` at uptime 3600.1 s; next start `started by self-restart: yes`, `reset reason: Software/System restart`, no `SetupOpened`; let back in at 1 h 51 min → `Joined` within 2 min; `/wifi/status` `startedBySelfRestart: true`.
    - §5 step 3: passed (2.4 GHz network renamed, lights on by `GET /on`): `Lost`, then 2 h without `SelfRestart`, lights on the whole time (owner observed); network back → `Rejoined … after 7252 s` within seconds; `/wifi/status` `losses: 1`, `lastLossSeconds: 7252`.
    - §5 step 4: passed, with the network away for 2 h 11 min instead of 70 min (lights off by `GET /off`): `SelfRestart` 3600.0 s after `Lost` and again 3600.1 s after that boot; both starts `started by self-restart: yes`, `Software/System restart`, no `SetupOpened`; network back → `Joined` within seconds.
    - After a power-on (USB unplugged and plugged in, see T007): `/wifi/status` `startedBySelfRestart: false`. The start-up line itself is printed before the USB passthrough brings the serial port back, so it was not captured after a power-on; after resets over USB it read `started by self-restart: no`.
- [X] T046 PR 4 evidence (native, builds, upload, on-device, each labeled). README: add the self-restart rule. Open the PR to `develop` and report it to the owner. Done: PR #73, merged 2026-12-16; the on-device check T045 was run after the merge (see above, PR #75).

**Checkpoint**: All of FR-012 holds.

---

## Phase 8: User Story 4: the owner can see that the connection had problems (P3), PR 5

**Goal**: `GET /wifi/status` reports the connection history since start (FR-016, contracts/wifi-status.md).

**Independent Test**: Natively: the formatter output for a fixed `ConnectionRecord` matches the contract byte for byte. On the lamp: quickstart §8 (two losses in one boot).

### Tests (write first; they must fail)

- [X] T047 [US4] Declare `bool formatWifiStatusJson(const ConnectionRecord &record, char *buffer, std::size_t size)` and `WifiStatusJson::BUFFER_SIZE` in the new `lib/WifiStatusJson/WifiStatusJson.h`, with a stub that returns `false`. Follow `lib/OtaStatusJson/OtaStatusJson.h` for the layout and the compile-time size.
- [X] T048 [US4] Write `test/test_wifi_status_json/test_wifi_status_json.cpp`, with the fields per contracts/wifi-status.md and data-model.md (`ConnectionRecord.firstJoinAfterSeconds`, `ConnectionRecord.joinedForSeconds`, `ConnectionRecord.losses`, `ConnectionRecord.lastLossSeconds` as `null` when none, `ConnectionRecord.startedBySelfRestart`):
  - the contract example, exactly;
  - no loss yet;
  - the longest reply (max digits everywhere), which must fit `BUFFER_SIZE`;
  - a buffer one byte too small returns `false`;
  - the reply contains no `ssid`, no network name, and no password field.

### Implementation

- [X] T049 [US4] Implement `lib/WifiStatusJson/WifiStatusJson.cpp` until T048 passes. Plain C++, `snprintf` only.
- [X] T050 [US4] In `lib/LightWebServer/LightWebServer.h/.cpp`:
  - add a `const WifiSupervisor&` constructor parameter;
  - add the route `GET /wifi/status`, with a `static` buffer of `WifiStatusJson::BUFFER_SIZE`: 200 with `application/json`, or 500 if formatting fails;
  - add the help-text line from contracts/wifi-status.md.

  Update the construction in `src/main.cpp`.
- [X] T051 [US4] README endpoint list: add `/wifi/status`. It is read-only, unauthenticated, home network only, and contains no secrets (Principle IV).
- [X] T052 PR 5 evidence, per [quickstart.md](quickstart.md): native tests, builds and sizes, upload, on-device quickstart §8 (status values after a normal start; two outages of about 5 min in one boot: `losses: 2`, `lastLossSeconds` within 10 s of the log, SC-006) and §7 (no network name or password in the reply). Open the PR to `develop` and report it to the owner.

  Done (2026-12-16, `develop` 84b63d7 flashed over USB as release build `0.5.0`, serial log at 115200; lamp started by power-on or reset over USB (labeled)): §8 step 1 after a normal start: `losses: 0`, `lastLossSeconds: null`, `startedBySelfRestart: false`. §8 step 2: two outages in one boot (687 s, 325 s): `losses: 2`, `lastLossSeconds: 325`, equal to the log. §7: no secrets in the reply.

**Checkpoint**: All four user stories are complete.

---

## Phase 9: Release and close

- [X] T053 Per [quickstart.md](quickstart.md) §6, open the release PR `develop` → `main` with `#minor` in the title. The description records the on-device check of the candidate firmware, including quickstart §6 (a full update cycle after a power cycle with the router off: join, check, install the next test release), labeled as an OTA update (SC-008, Principle III). It states anything not run.

  Done: release PR #76, merged 2026-12-21 (merge commit `036d27a`). Quickstart §6 (2026-12-21, times UTC; OTA update by the candidate, which was flashed over USB): `develop` 47a0160 as release build `0.4.0`, flashed while the lamp was locked out by the FRITZ!Box MAC filter; power cycle (USB unplugged and plugged in) still locked out: `SetupOpened` at 31 s; let back in: `SetupClosed (SavedNetworkBack)` at 19:26:47, the check found `0.5.0`, installed it from GitHub, restart at 19:27:11; `/build/info` `0.5.0` / `bd0b0ca`, `lastCheck` `upToDate`.
- [X] T054 After the owner merges (record in [tasks.md](tasks.md)): open a back-merge PR `main` → `develop`. Watch a lamp take the release by OTA: `/build/info` shows the new version, and, if PR 5 is in the release, `/wifi/status` answers. Record this in the back-merge PR.

  Done (2026-12-21, times UTC): release run 50884987061 published `v0.6.0`; its checks printed `OK` (release version `0.6.0`, tag unused, image contains `0.6.0`, `version.txt` and tag match); the published `version.txt` is exactly `0.6.0\n`. The lamp on `v0.5.0`, restarted over USB with the lights off, checked at start (19:53:01), installed `v0.6.0` by OTA and restarted at 19:53:30; `v0.6.0` joined its saved network 3 s after its start (details kept across the update). `/build/info` `0.6.0` / `036d27a` / `2026-12-21T19:51:37` (the CI release build); `/wifi/status` answers (`firstJoinAfterSeconds: 3`, `losses: 0`, `startedBySelfRestart: false`); `/ota/status` `upToDate`, next check in 24 h. Back-merge PR: `feature/sync-main-into-develop-v0.6.0`.
- [X] T055 Tick the tasks in this file with the results. Report to the owner that finding G1 in `feature_backlog/repo_constitution_analysis_2026-12-12.md` can be closed; that file is untracked and the owner's, so edit it only if asked. Also report that this feature settles the constitution's open follow-up "relay state after power-up, reset, OTA reboot and loss of connectivity" (FR-010, FR-011), for the next constitution amendment.

  Done (2026-12-21): tasks ticked; both points reported to the owner in the back-merge PR.

---

## Dependencies and execution order

```text
T001 ─> Part A (T002–T007, PR 1) ─> Part B (T008–T011) ─> US1 (T012–T016) ─> US2 (T017–T021) ─> US3a (T022–T026) = PR 2
                                                                                                         │
                                                                         Adapters + wiring (T027–T038) = PR 3
                                                                                │
                                                  ┌─────────────────────────────┴───────────────┐
                                     US3b self-restart (T039–T046) = PR 4          US4 /wifi/status (T047–T052) = PR 5
                                                  └─────────────────────────────┬───────────────┘
                                                                     Release (T053–T055)
```

- US2 and US3 core build on the US1 state machine (same file), so they run in sequence.
- PR 4 and PR 5 are independent of each other; either can go first, or be released later.
- Within a phase, a test task always comes before its implementation task.

## Parallel opportunities

- T003 and T004 (different files) alongside T002.
- T009 alongside T010.
- T027 and T028 (two adapter files). T029 follows T028.
- T044 (adapter) alongside T040–T043 (core).
- All of Phase 8 alongside Phase 7, on separate branches.

## Implementation strategy

- **MVP**: PR 1 + PR 2 + PR 3 (US1–US3). This fixes G1 on the lamp and could be released on
  its own.
- **Increment 2**: PR 4 (self-restart, the safety net for a stuck connection).
- **Increment 3**: PR 5 (`/wifi/status`, diagnosis).

## Notes

- Library behaviors taken from source reading (research R1, R3, R6) stay **unverified** until
  T033–T036 run. Report them that way.
- If T035 forces the R3 fallback, it is an adapter-only change. The contracts and the core
  stay as they are.
