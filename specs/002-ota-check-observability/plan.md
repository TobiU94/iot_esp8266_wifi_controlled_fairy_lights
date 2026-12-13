# Implementation Plan: Reliable, Observable Update Checks

**Branch**: `feature/002-ota-check-observability` | **Date**: 2026-12-13 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/002-ota-check-observability/spec.md`

## Summary

Lamps that are powered only for short periods today rarely reach their first update check:
it runs 24 hours after start. When a check fails, nobody can see it or why. This feature
changes the following, all held in RAM since the last start:

- **Observable checks:** the lamp records every check's outcome, reason and consecutive
  failures, and reports them in `/ota/status`. For each check and install, the status
  shows the time since it happened and, once known, the real UTC time.
- **New schedule:** the first check runs right after start. A failed check is retried
  after 1, 2, 4 … minutes, never more than 24 hours apart. The status says when the next
  check is due.
- **Lights-aware installs:** an automatic check that finds a release while the lights are
  on doesn't install it yet. The update waits until the lights are switched off, or until
  the next automatic check.

Technical approach (see [research.md](research.md)):

- The schedule and all records live in the core `OtaUpdater`, driven by a `tick()` on
  every `loop()` pass.
- Two new focused contracts: `IWallClock` for the real time over SNTP, and `ILightState`
  for the commanded relay state.
- `IVersionSource` reports why a fetch failed.
- `/ota/status` only gains fields.

## Technical Context

**Language/Version**: C++17 (firmware and native tests), Arduino framework for ESP8266
core 3.1.2 (`framework-arduinoespressif8266` 3.30102.0)

**Primary Dependencies**: PlatformIO `espressif8266` (not pinned, see research R12);
ESP8266HTTPClient, ESP8266httpUpdate, ESP8266WebServer, WiFiManager; lwIP SNTP through
`configTime()` (part of the core, no new library)

**Storage**: none. RAM only, nothing kept across restarts (spec FR-019).

**Testing**: GoogleTest/GoogleMock in `pio test -e native` with `StrictMock` contract
doubles and fake clocks; on-device check per [quickstart.md](quickstart.md)

**Target Platform**: NodeMCU v2 (ESP8266, 80 KB RAM, 4 MB flash, layout `eagle.flash.4m1m.ld`)

**Project Type**: embedded firmware with a small HTTP API

**Performance Goals**:

- First check ≤ 10 s after Wi-Fi is up (SC-001).
- A waiting install starts ≤ 10 s after `/off` (FR-022).
- `/on` and `/off` answer within 1 s, with or without the time service (SC-007).

**Constraints**:

- No new kind of blocking in `loop()`: checks and installs block as today (FR-020).
- **Blocking limit (Principle VIII)**: one version lookup blocks `loop()` for at most
  about 100 s in the worst case (two hosts because of GitHub's redirect, each with DNS
  ≤ 10 s, connect and TLS handshake ≤ 15 s each, fixed in the ESP8266 TLS client, and
  response and body ≤ 5 s each with the explicit `http.setTimeout(5000)`). Measured in
  PR 1: 3.1–3.8 s normally, under 0.1 s without name resolution, 15.0 s for a server
  that never answers. An install blocks until the restart or the failure, as today,
  with each stall ≤ 8 s; measured about 27 s. Details: research R11. Freeing checks
  from blocking stays finding C5.
- Overflow-safe interval arithmetic.
- No Arduino `String` in core logic.
- The status buffer, about 640 bytes, is `static`; RAM use is reported with the image size in each PR.
- The image must fit the OTA budget: today 493,975 of 1,044,464 bytes.

**Scale/Scope**: one lamp, one owner. About 8 existing files changed; new: 2 contracts
(`IWallClock`, `ILightState`), 1 adapter (`Esp8266WallClock`) and 2 pure modules
(`OtaStatusJson`, `UtcTime`); an estimated 60–80 new native tests

No NEEDS CLARIFICATION items remain: the spec's clarifications and research R1–R12
settled them.

## Constitution Check

*GATE: checked before Phase 0, re-checked after Phase 1 design (below).*

| Principle | How the plan complies | Gate |
|---|---|---|
| I. Platform abstraction | Schedule, records, time derivation, ISO formatting and the waiting-update rules are core logic in `lib/OtaUpdater/`. SNTP and the relay are reached only through `IWallClock` and `ILightState`, injected by reference in `src/main.cpp`. | Pass |
| II. Explicit failure behavior | Each dependency's failure states are in the spec's failure table: server unreachable, invalid version, install failed, no or implausible time, lights on. Each failure is shown in `/ota/status`. "Lights on" is the commanded state, not a measured one. | Pass |
| III. Recoverable field updates | What is installed, and how, is unchanged (FR-018); only *when* changes. The OTA path is checked on the device (quickstart §3) before release. Flash growth is reported in each PR. | Pass, but needs the on-device check |
| IV. Network exposure | No new endpoint. `/ota/status` gains read-only fields. A new outbound NTP connection (UDP 123) is documented in the spec. `/off` can now start a waiting install, documented as a known limitation. | Pass |
| V. Incremental change | Four PRs, each test-first and each leaving `develop` releasable (trajectory below). The rename `checkForUpdateIfDue()` → `tick()` is its own commit, with no behavior change. | Pass |
| VI. Tests and gates | Everything above runs in native tests with fake clocks. Each new or changed adapter has a verification record (below). | Pass |
| VII. Labeled evidence | Each PR uses the template's evidence types (native test, firmware build, board upload, on-device check, OTA update). README updated with the new status fields. | Pass |
| VIII. Timing discipline | The blocking limit of a lookup is written down (Constraints) and enforced by an explicit timeout, then measured. `tick()` only does work when a check is due or an update waits, and allocates nothing otherwise. SNTP is asynchronous in lwIP. Wait math is wrap-safe in 32 bits; event ages use a 64-bit uptime (data model). RAM and flash use are reported in each PR. | Pass |
| IX. Simplicity | Two small contracts with one method each; no observer framework. `OtaUpdater` keeps one job: deciding when to check and when to install. JSON formatting moves out of the web server's request handler into a pure formatter (`lib/OtaStatusJson/`), so it can be tested natively; the handler only sends. | Pass |

### Adapter verification records (Principle VI)

| Adapter | Change | Verification |
|---|---|---|
| `Esp8266VersionSource` | Returns `VersionFetch` with an error reason; explicit 5 s HTTP timeout (connect and TLS stay at the library's 15 s) | Not natively testable (HTTPClient). On-device: quickstart steps 4–5 (reason visible in `/ota/status`) and step 11 (lookup duration). Unverified until then. |
| `Esp8266WallClock` | New: `configTime`, `time(nullptr)` | Not natively testable (lwIP SNTP). On-device: quickstart steps 3 and 10. Plausibility and formatting are core logic and natively tested. |
| `RelayController` as `ILightState` (`lib/Hal/ILightState.h`) | `lightsOn()` returns the commanded state | Native test in `test_relay_controller` with the HAL mock. |
| `LightWebServer` | Status JSON gains fields | The JSON is built by the pure `OtaStatusJson` formatter, natively tested, with the buffer size pinned by a test of the largest reply. The handler only sends it with the status code. On-device: quickstart steps 1–2. |
| `src/main.cpp` | Wires the new contracts, calls `tick()` | Firmware build, plus on-device quickstart §2 and §3. |

## Trajectory

Four feature PRs into `develop`, then one release. Each PR starts with tests that fail for
the intended reason, keeps all existing tests green, and leaves `develop` releasable on its
own. The order puts visibility first, so each later step can be watched on the lamp.

```text
PR 1: Observable checks ──> PR 2: New schedule ──> PR 3: Lights-aware install ──> PR 4: Real time ──> Release
      (US1, P1)                   (US2+US3, P1/P2)       (US4, P2)                      (US1 "at")
```

### PR 1: Observable checks (User Story 1, without real time)

- `IVersionSource` → `VersionFetch` (contract, mock, adapter). The adapter sets an
  explicit 5 s HTTP timeout; the lookup duration is measured (quickstart step 11).
- `CheckRecord`: outcome, sanitized reason, consecutive failures. Manual and automatic
  checks both record; the status lookup doesn't (FR-005).
- 64-bit uptime in the core; `agoSeconds` for `lastCheck` and `lastInstall`.
- Refactor commit first: move the `/ota/status` JSON into the pure formatter
  `lib/OtaStatusJson/`, pinned by tests of the `v0.4.0` output.
- `/ota/status` gains `lastCheck` (with `at` always `null` for now). The buffer becomes
  `static`, and a test pins the largest reply.
- README: status fields.
- Evidence: native tests, release build with flash and RAM size, on-device steps 1, 2,
  4 (reason only) and 11.

### PR 2: New schedule (User Stories 2 and 3)

- Commit 1, refactor: `checkForUpdateIfDue()` → `tick()`, no behavior change.
- First check at the first `tick()` after `setup()`. Wi-Fi is already up, because
  `autoConnect` blocks until then.
- Backoff: `min(base << (n−1), interval)`, base 60 s, with the optional build flag
  `OTA_RETRY_BASE_MS`. Reset after a check that reaches the server; manual checks
  don't move the schedule.
- `nextCheckInSeconds` in the status.
- Tests: wrap-around, cap reached at the 12th failure, the gap never exceeds the
  interval (SC-005).
- Evidence: on-device steps 1, 4, 5, and the full OTA path (quickstart §3), because the
  check path changed.

### PR 3: Lights-aware install (User Story 4)

- `ILightState` in `lib/Hal/ILightState.h`, implemented by `RelayController`, injected into `OtaUpdater`.
- Waiting update: postpone while the lights are on. `tick()` installs within one loop
  pass after the lights go off. The next automatic check that finds an update installs
  it anyway. A manual check installs at once.
- `waitingUpdate` in the status.
- Evidence: on-device steps 6–9, and the full OTA path again.

### PR 4: Real time (User Story 1, `at` fields)

- `IWallClock` plus the adapter `Esp8266WallClock`; `configTime` after Wi-Fi is up.
- Plausibility floor: the build time, else 2026-12-13T00:00:00Z. Pure ISO 8601
  formatting; `at` filled in for `lastCheck` and `lastInstall`.
- Spec Network exposure: outbound NTP documented in the README.
- Evidence: on-device steps 3 and 10, and the full OTA path, because `setup()` changed (Principle III).

### Release

- Release PR `develop` → `main` with `#minor` (new status fields and behavior), recording
  the on-device check of the candidate firmware (Safety and Release Constraints).
- Back-merge `main` → `develop`.
- Watch the lamp: `/build/info` shows the new version, and `/ota/status` shows
  `upToDate` and a next check about 24 h away. Record the result in the back-merge PR.

**Why this order:** PR 1 changes nothing in *when* things happen, so it carries the lowest
risk and makes the later PRs observable. PR 2 delivers the main value: short-powered lamps
get updates. PR 3 needs PR 2's `tick()`. PR 4 is independent and lowest priority; it could
move earlier or be dropped from the release without affecting the others.

**Optional earlier release:** after PR 2, `develop` already holds a coherent improvement.
The owner can release then, and release PRs 3–4 later.

## Project Structure

### Documentation (this feature)

```text
specs/002-ota-check-observability/
├── spec.md
├── plan.md              # this file
├── research.md          # decisions R1–R12
├── data-model.md        # records, schedule, waiting update, time derivation
├── quickstart.md        # host and on-device validation
├── contracts/
│   ├── ota-status.md       # /ota/status body
│   └── core-boundaries.md  # IVersionSource, IWallClock, ILightState, OtaUpdater surface
├── checklists/requirements.md
└── tasks.md             # /speckit-tasks (not yet created)
```

### Source Code (repository root)

```text
include/
├── ota_config.h                 # + OTA_RETRY_BASE_MS (optional, default 60000), HTTP_TIMEOUT_MS
└── BuildInfo.h                  # build time feeds the plausibility floor
lib/
├── OtaUpdater/
│   ├── OtaDependencies.h        # VersionFetch; + IWallClock
│   ├── OtaUpdater.h/.cpp        # CheckRecord, schedule, waiting update, tick(), 64-bit uptime
│   └── UtcTime.h/.cpp           # new: plausibility, ISO 8601 formatting (pure)
├── Hal/
│   └── ILightState.h            # new: "are the lights on?" contract
├── Esp8266Ota/
│   ├── Esp8266VersionSource.h   # returns VersionFetch with reason, explicit timeout
│   └── Esp8266WallClock.h       # new: configTime / time(nullptr)
├── OtaStatusJson/               # new: pure /ota/status formatter (moved out of LightWebServer)
├── RelayController/             # implements ILightState
└── LightWebServer/              # sends the formatted status, static buffer
src/main.cpp                     # wiring, tick()
test/
├── mocks/                       # MockVersionSource (VersionFetch), MockWallClock, MockLightState
├── test_ota_updater/            # records, schedule, waiting update
├── test_ota_status_json/        # new: status body, largest reply
├── test_utc_time/               # new: plausibility, formatting
└── test_relay_controller/       # lightsOn()
README.md                        # /ota/status fields, NTP, schedule
CLAUDE.md                        # architecture table: new contracts and modules
```

**Structure Decision**: Existing layout. New code follows the layer table in CLAUDE.md:
contracts in `OtaDependencies.h` and `lib/Hal/`, core in `lib/OtaUpdater/` and
`lib/OtaStatusJson/`, adapters in `lib/Esp8266Ota/`, composition in `src/main.cpp`.

## Post-design Constitution Re-check

The design artifacts ([data-model.md](data-model.md), [contracts/](contracts/),
[quickstart.md](quickstart.md)) introduce no violation:

- The contracts carry no Arduino types.
- Every failure state has a visible status value.
- `/ota/status` changes only by adding fields.
- No new endpoint.
- Every adapter has a verification route.

The consistency analysis (2026-12-13) found one constitution gap and settled it with the
owner: the blocking limit of a lookup (Principle VIII) is now written down, enforced by an
explicit timeout and measured (Constraints, research R11). Also decided: FR-024 now says
an install gets the newest published release (research R7); `ILightState` lives in
`lib/Hal/` (research R6); SC-007 is measured on `/on` and `/off`.

## Complexity Tracking

No violations to justify.
