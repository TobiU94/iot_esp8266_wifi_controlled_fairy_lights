# Implementation Plan: Control the Lamps from Home Assistant

**Branch**: `feature/003-home-assistant-integration` | **Date**: 2026-12-21 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/003-home-assistant-integration/spec.md`

## Summary

Each lamp joins the owner's MQTT broker and appears in Home Assistant (HA) by itself, as an
on/off light named "Fairy Lights <suffix>". HA switches it within a second; switches made
through `/on` and `/off` show up in HA; a lamp without power shows as unavailable. The owner
enters the broker details on a new settings page, `/ha/settings`. A new `/ha/status` says
whether the link works and, if not, why. A lamp without broker settings behaves exactly as
today, and a broker problem never stops web control or update checks.

Technical approach (see [research.md](research.md)):

- **Core state machine `HaLink`** (`lib/HaLink/`), shaped like spec 004's `WifiSupervisor`:
  an `enum class` phase, a non-blocking `tick()` on `IClock`, one action and one log event
  per tick, natively tested per transition ([data-model.md](data-model.md)).
- **MQTT through PubSubClient 2.8**, pinned exactly, behind the contract `IBrokerClient`.
  One connection attempt blocks at most 0.3 s when the broker host is off, and ≤ 1.6 s for a
  broker that accepts TCP but never answers (research R2). Keepalive 30 s: a 15 s update
  check doesn't drop the link, and a power cut shows within 45 s (R3).
- **HA discovery** as a light, with retained config, state and availability; a last will
  `offline`; re-announced after each connect and when HA restarts (R5). Stale retained
  commands are deleted on connect (R4).
- **Settings** in one CRC-protected record in the EEPROM sector, which OTA updates don't
  touch (R7), managed by the core `BrokerSettingsService`. The form and status bodies come
  from pure, tested formatters.
- **Flash wear limits** on the unauthenticated settings page: no write when nothing changed
  (that save only reconnects), one save per 10 s, 20 writes per power-on (R14).
- **"Offline" before an install**: `OtaUpdater` notifies a new `IInstallListener` right before
  installing; the link tells HA it's unavailable and reconnects if the install fails (R11).
- **Web switches reach HA** because the link compares the commanded state with the last
  reported one on every tick (R9). The link switches the relay through a new
  `ILightControl` contract (R10).

## Technical Context

**Language/Version**: C++17 (firmware and native tests). Arduino framework for ESP8266
core 3.1.2 (`framework-arduinoespressif8266` 3.30102.0).

**Primary Dependencies**: new: `knolleary/PubSubClient@2.8` (exact pin, research R1). Existing:
`tzapu/WiFiManager@2.0.17`, ESP8266WiFi, ESP8266WebServer, ESP8266mDNS, the core's `EEPROM`.

**Storage**: the broker settings in one 267-byte record in the EEPROM sector (flash
0x3FB000; data model "SettingsRecord"). The link state and counters are in RAM only, from the
last restart.

**Testing**: GoogleTest/GoogleMock in `pio test -e native`, with `StrictMock` contract doubles
(`MockBrokerClient`, `MockSettingsStorage`, `MockLightControl`, `MockInstallListener`) and `FakeClock`. On-device
checks per [quickstart.md](quickstart.md) with the owner's HA and Mosquitto add-on.

**Target Platform**: NodeMCU v2 (ESP8266, 80 KB RAM, 4 MB flash, layout `eagle.flash.4m1m`).

**Project Type**: embedded firmware with a small HTTP API and an MQTT client.

**Performance Goals** (spec FR-005, FR-006, FR-011, FR-015, measured on the lamp, FR-013b):

- An HA command switches the relay in the same `loop()` pass in which it's read (≪ 1 s).
- A switch from any source is reported on the next pass (≪ 2 s).
- Unavailable in HA ≤ 45 s after a power cut (keepalive 30 s × 1.5); back ≤ 60 s after the
  broker returns (backoff capped at 30 s).

**Constraints**:

- **`tick()` blocks only inside a connection attempt**: ≤ 0.3 s typical worst case (host
  off), ≤ 1.6 s for a stalled broker (research R2; accepted by the owner, spec FR-013 and
  FR-014). Attempts are ≥ 5 s apart.
- Update checks and installs block `loop()` as accepted in spec 002 (FR-013a); the link
  survives blocks up to 15 s (R3).
- No Arduino `String` in core code. The `/ha/status` and form buffers are `static`, sized by
  tests that pin the longest output.
- Starts only after the first Wi-Fi join of a boot, like the other network services (spec 004).
- Flash: baseline 503,473 of 1,044,464 bytes (research R13); estimated +15–25 KB. Measured in
  every PR (FR-018).

**Scale/Scope**: a handful of lamps, one owner, one broker.

- New: 4 contracts (`ILightControl`, `IBrokerClient` with `IBrokerMessageHandler`,
  `ISettingsStorage`, `IInstallListener`); 2 core modules (`BrokerSettingsService`, `HaLink`); 5 pure formatters
  or codecs (`LampIdentity`, `HaMessages`, `BrokerSettingsCodec`, `HaStatusJson`,
  `HaSettingsPage`); 2 adapters (`Esp8266BrokerClient`, `Esp8266SettingsStorage`);
  `include/ha_config.h`.
- Changed: `OtaUpdater` (takes `IInstallListener&`, calls it before an install; its test
  fixture gains a mock), `RelayController` (implements `ILightControl`), `LightWebServer` (3 routes, help
  text, web switch log lines), `src/main.cpp`, `platformio.ini`, README.
- An estimated 80–120 new native tests.

No NEEDS CLARIFICATION items remain: the spec's clarifications (2026-12-13 and 2026-12-21,
including the owner decisions after the analysis) and research R1–R14 settled them.

## Constitution Check

*GATE: checked before Phase 0, re-checked after Phase 1 design (below).*

| Principle | How the plan complies | Gate |
|---|---|---|
| I. Platform abstraction | The meaning of MQTT commands, the link rules and times, the settings rules, and all message and page formats are core logic. PubSubClient, `WiFiClient` and `EEPROM` are reached only through `IBrokerClient` and `ISettingsStorage`; the relay through `ILightControl`. Adapters are built in `src/main.cpp` and injected by reference. Contracts state units, bounds and failure semantics ([contracts/core-boundaries.md](contracts/core-boundaries.md)). | Pass |
| II. Explicit failure behavior | The spec's failure table maps to the link phases and reasons (data model); each change is logged and shown by `/ha/status`. The settings storage has its own failure table in the spec (normal, degraded by the wear limits, unavailable on a failed write, invalid when corrupt); corrupt settings are never silently replaced. Not detectable, and stated: whether HA runs; whether the light lights. The published state is the commanded state, and the HA device model text says so (FR-007). The relay is never switched by a link event (FR-012). | Pass |
| III. Recoverable field updates | The link runs alongside updates and doesn't block them (R11). The one change to the update code, the install notice, is its own PR with native tests; a failed install still leaves the previous firmware running, and the link reconnects (FR-016a). The settings sit outside the OTA area (R7). Flash growth is measured in every PR. The release records a full update cycle with the link active (quickstart §9). Wi-Fi provisioning and the setup page are untouched (FR-019). | Pass, needs the on-device check |
| IV. Network exposure | New: four MQTT topics, `/ha/settings` (GET/POST) and `/ha/status`. Each one's exposure is documented ([contracts/](contracts/)). The settings page is unauthenticated by owner decision (spec, 2026-12-13), documented as a known limitation together with the unencrypted broker connection. The password is never compiled in, committed, logged, published, or returned (FR-022, quickstart §8); form values are HTML-escaped (R8). The command topic is protected by the broker login. The settings page can't wear out the flash (FR-020f, R14). | Pass |
| V. Incremental change | Six PRs, each test-first and each leaving `develop` releasable (Trajectory). PR 1 carries the spec documents on `feature/003-home-assistant-integration`; later PRs use `feature/003-home-assistant-integration-<part>`. The `ILightControl` refactor changes no behavior. | Pass |
| VI. Tests and gates | Every link transition, backoff boundary, validation rule, merge rule, record layout and formatter output runs natively. Adapter behavior is checked on the lamp, with a verification record for each (below). | Pass |
| VII. Labeled evidence | Every PR states native tests, firmware build with size, board upload, on-device steps: run or not run. README: HA setup, endpoints, known limitations. | Pass |
| VIII. Timing discipline | The one new block, a connection attempt, is bounded and documented (R2; the 1.6 s case accepted in the spec). `installStarting()` publishes one message and closes the connection. Waits use the 64-bit uptime with wrap-safe updates. No `delay()`. Heap: one MQTT buffer allocated once; no `String` in core code. | Pass |
| IX. Simplicity | One state machine with one job; settings in their own service. A state comparison instead of an observer framework (R9). Three small contracts, each needed for native tests. No state-machine library. | Pass |

### Adapter verification records (Principle VI)

| Adapter | Change | Verification |
|---|---|---|
| `Esp8266BrokerClient` (new) | PubSubClient 2.8 on `WiFiClient`: timeouts 300 ms / 1 s, keepalive 30 s, buffer size, will, CONNACK code mapping | Not natively testable (network stack, library). On-device: quickstart §3, §5, §6 step 1, §7. Unverified until then. |
| `Esp8266SettingsStorage` (new) | `EEPROM.begin/get/put/commit/end` of one record | Not natively testable (flash). On-device: quickstart §3 steps 4–5 (survives a restart), §9 (survives an update). The codec around it is native-tested, including an erased sector. |
| `RelayController` | implements `ILightControl` (existing methods) | Existing native tests plus a test through the interface. |
| `LightWebServer` | routes `/ha/settings` (GET, POST, 405 otherwise) and `/ha/status`; help text with suffix; log lines for web switches (FR-013b) | Bodies come from native-tested formatters; form parsing in the adapter only maps fields. On-device: quickstart §2 steps 2–4, §6. |
| `src/main.cpp` | MAC → `LampIdentity`; settings load; link wiring and event log; `tick()` order (R11); `HaLink` built before `OtaUpdater` and passed as its install listener (a do-nothing listener in PR 4) | Firmware build, then quickstart §2–§9. |

## Trajectory

Six feature PRs into `develop`, then one release. Each PR starts with tests that fail for
the intended reason, keeps all existing tests green, and leaves `develop` releasable on its
own.

```text
PR 1: Groundwork ─> PR 2: Broker settings ─> PR 3: HaLink core ─> PR 4: Install notice ─> PR 5: Adapter + wiring ─> PR 6: /ha/status ─> Release
 (identity, ILight-   (store, page, wear      (rules, messages;    (OtaUpdater tells a     (Stories 1–4 on        (Story 5 sc. 7)   (#minor)
  Control, suffix)     limits; no link yet)    native only)         listener; FR-016a)      the lamp)
```

### PR 1: Groundwork

- The spec documents (`specs/003-home-assistant-integration/`) travel with this PR.
- `ILightControl` in `lib/Hal/`; `RelayController` implements it. Refactor commit, no
  behavior change.
- `LampIdentity` (pure, from 6 MAC bytes) with tests; `main.cpp` builds it at start.
- Help page `/` shows the suffix (FR-003, FR-010).
- Evidence: native tests; release build with size; on-device: the suffix on `/` matches the
  router name `ESP-<suffix>`.

### PR 2: Broker settings (Story 5 scenarios 1, 2, 4, 5; FR-019, FR-020, FR-022)

- `ISettingsStorage` and its mock; `BrokerSettingsCodec`; validation, merge rules and save
  limits; `BrokerSettingsService`; `HaSettingsPage` formatter. Tests for every rule of the data
  model, erased and corrupt records, the revision and retry request counters, HTML escaping,
  and the longest page.
- `Esp8266SettingsStorage`; routes `GET`/`POST /ha/settings` with the `429` answers; help text;
  the "settings saved" log line.
- Nothing connects yet. The page says "HA link: not available in this firmware yet", so a
  release from this state is honest. README: the settings page and its known limitation.
- Evidence: native tests, build with size, on-device quickstart §3 steps 1, 4, 5 (without
  the link) and §6 steps 2, 6 and 7.

### PR 3: `HaLink` core (rules of Stories 1–5, natively only)

- `IBrokerClient`, `IBrokerMessageHandler` and the mock; `HaMessages` (topics, config JSON);
  `HaLink` with phases, backoff, events and status; `include/ha_config.h`.
- Tests:
  - Every transition of the data model, with boundary times (4.999 s vs. 5 s, the 30 s cap,
    300 s), and clock wrap-around.
  - The connect sequence order (delete the retained command, subscribe, announce).
  - `offline` before a deliberate disconnect; none on a loss.
  - Commands, unknown payloads, HA's `online`, retry requests; a failed publish retried on the
    next tick; re-reading invalid settings doesn't count as a change.
  - Invariants: no attempt while not joined or Off; the relay is never switched except by
    a command; one event per tick; the password never appears in an event or the status.
- Not wired in `main.cpp`, so the firmware behaves as after PR 2. Evidence: native tests,
  release build.

### PR 4: Install notice (FR-016a)

- `IInstallListener` in its own header `lib/Hal/IInstallListener.h` (included by
  `OtaDependencies.h`; in `lib/Hal` so the link's tests don't build the updater library) and its mock. `OtaUpdater` takes it
  as a constructor argument and calls `installStarting()` once, right before installing, on the
  automatic and the requested path. The existing `OtaUpdater` test fixture gains the mock;
  tests that install expect the call (research R11).
- `HaLink` implements it, with tests: from `Connected`, `offline` and disconnect inside the
  call, the held-back event and an attempt on the next tick; nothing in the other phases.
- `main.cpp` passes a do-nothing listener until PR 5 wires the link, so the firmware behaves as
  before.
- Evidence: native tests, release build, board upload, and an update check on the lamp (debug
  build, short interval) to show the update path still works; the full update cycle is the
  release's (Principle III).

### PR 5: Broker adapter and wiring (Stories 1–4 on the lamp)

- Requires the owner's HA with the Mosquitto add-on, the MQTT integration and a lamp user
  (owner decision 2026-12-21: set up before this PR).
- `Esp8266BrokerClient` (research R2, R3); `platformio.ini`: `knolleary/PubSubClient@2.8`.
- `main.cpp`: build the link before `otaUpdater` and pass it as its install listener; `tick()`
  after `handleClient()` and before `otaUpdater.tick()` (R11); log its events with the uptime
  in ms. Web switch log lines (FR-013b).
- The settings page's "not available yet" note goes; the form saves into the running link.
- README: HA setup (broker login, write access to the command topic, IP address rather than
  `.local`), behavior, known limitations (unencrypted connection, unauthenticated page and its
  wear limits, Wi-Fi delays, long update checks may show the lamp unavailable, commands during an
  install are lost, up to 1.6 s answers while a broker accepts but doesn't answer).
- Evidence: native tests, build with size, board upload, on-device quickstart §2–§8 except the
  one-hour outage of §7 step 2 (in the release) and the `/ha/status` steps (PR 6). The 15 s case
  of research R3 is reported as unverified (owner decision).

### PR 6: `/ha/status` (Story 5 scenario 7, FR-021)

- `HaStatusJson` formatter with tests that pin each state, the nulls, escaping and the longest
  reply; `static` buffer; route and help text; README endpoint list.
- CLAUDE.md: the new contracts, core modules and adapters in the architecture table.
- Evidence: native tests, build, on-device quickstart §2 step 2, §6 step 5, §8 (no secret in
  the reply).

### Release

- Release PR `develop` → `main` with `#minor`. It records the candidate's on-device check:
  quickstart §7 step 2 (one hour without a broker, SC-005) and §9 step 1 (update cycle with the
  link active, and HA showing the lamp unavailable when the install starts).
- Back-merge `main` → `develop`; then quickstart §9 step 2 on the lamp.

**Why this order:**

- PR 1 is small and settles identity, which topics, IDs and the help page all depend on.
- PR 2 brings the only new flash write, with its wear limits, and lets the owner enter
  settings early.
- PR 3 puts every link rule under test before any network behavior changes.
- PR 4 keeps the one change to the update code small and separate, so it can be reviewed on its
  own.
- PR 5 is the risky step, where PubSubClient's real timing meets the lamp. It comes after
  the logic is settled, so a surprise there is an adapter change.
- PR 6 is independent of PR 5 apart from the link status and can be folded into it if the
  owner prefers fewer PRs.

## Project Structure

### Documentation (this feature)

```text
specs/003-home-assistant-integration/
├── spec.md
├── plan.md              # This file
├── research.md          # Phase 0: R1–R14
├── data-model.md        # Phase 1: identity, settings, record, phases, events, status, times
├── quickstart.md        # Phase 1: host and on-device validation
├── contracts/
│   ├── core-boundaries.md   # ILightControl, IBrokerClient, ISettingsStorage, services
│   ├── mqtt-topics.md       # topics, sequence, discovery payload
│   └── ha-http.md           # /, /ha/settings, /ha/status
├── checklists/requirements.md
└── tasks.md             # Phase 2 (/speckit-tasks; not created here)
```

### Source Code (repository root)

```text
include/
└── ha_config.h                    # new: link times (PR 3)
lib/
├── Hal/ILightControl.h            # new contract (PR 1)
├── Hal/IInstallListener.h         # new contract (PR 4)
├── OtaUpdater/                    # OtaUpdater calls IInstallListener (PR 4)
├── RelayController/               # implements ILightControl (PR 1)
├── BrokerSettings/                # new core (PR 2)
│   ├── BrokerSettingsDependencies.h   # ISettingsStorage
│   ├── BrokerSettings.h               # settings, validation, merge
│   ├── BrokerSettingsCodec.h/.cpp
│   └── BrokerSettingsService.h/.cpp
├── HaSettingsPage/                # new pure formatter (PR 2)
├── HaLink/                        # new core (PR 1: LampIdentity; PR 3: the rest)
│   ├── HaLinkDependencies.h           # IBrokerClient, IBrokerMessageHandler
│   ├── LampIdentity.h/.cpp
│   ├── HaMessages.h/.cpp
│   └── HaLink.h/.cpp
├── HaStatusJson/                  # new pure formatter (PR 6)
├── Esp8266Ha/                     # new adapters
│   ├── Esp8266SettingsStorage.h/.cpp  # PR 2
│   └── Esp8266BrokerClient.h/.cpp     # PR 5
└── LightWebServer/                # routes, help text, log lines (PR 1, 2, 4, 5)
src/main.cpp                       # wiring (PR 1, 2, 4)
platformio.ini                     # PubSubClient pin (PR 5)
test/
├── mocks/                         # MockLightControl, MockSettingsStorage, MockBrokerClient, MockInstallListener
├── test_ota_updater/              # fixture gains the listener mock (PR 4)
├── test_lamp_identity/            # PR 1
├── test_broker_settings/          # PR 2
├── test_ha_settings_page/         # PR 2
├── test_ha_messages/              # PR 3
├── test_ha_link/                  # PR 3
└── test_ha_status_json/           # PR 6
```

**Structure Decision**: this follows the layering in CLAUDE.md: contracts and core logic in
`lib/`, adapters in their own `lib/Esp8266Ha/` folder, composition in `src/main.cpp`. The
settings are a separate core module from the link because they have their own job (load,
validate, save) and are used by the web adapter too.

## Post-design Constitution Re-check

The design artifacts ([data-model.md](data-model.md), [contracts/](contracts/),
[quickstart.md](quickstart.md)) introduce no new violation:

- The contracts carry no Arduino types; none returns the password, and the status and events
  exclude it by type.
- Every spec failure state maps to a phase and reason, a log event and a `/ha/status` field.
- Every new topic and address has its exposure documented.
- Every adapter has a verification route. The library behaviors of research R2–R4 come from
  reading the source and stay unverified until the quickstart steps run.
- The only bounded block beyond spec 002's is a connection attempt (≤ 1.6 s), accepted in the
  spec (FR-013, FR-014).

## Complexity Tracking

No unjustified violations. The 1.6 s worst case of a connection attempt (research R2) was
listed here as deviation D1; the owner accepted it on 2026-12-21, and the spec now states it
(FR-013, FR-014) with a known-limitation entry in the README (PR 5).

## Owner Decisions after the Analysis (2026-12-21)

All open items are closed; the spec's Clarifications record them.

| Topic | Decision | Where |
|---|---|---|
| Flash wear from the settings page | No write when unchanged (that save reconnects), one save per 10 s, 20 writes per power-on | spec FR-020f, research R14, data model "Save limits" |
| Stalled broker (1.6 s) | Accepted as a known limitation, PubSubClient stays | spec FR-013, FR-014, research R2 |
| HA during an install | Publish `offline` before an install via `IInstallListener` (constructor argument) | spec FR-016a, research R11, PR 4 |
| Changed user, empty password | Refused; the new user's password is required | spec FR-020b, data model "Validation" |
| Field limits and rules | Address and user ≤ 63, password ≤ 127; `.local` refused; clearing the address keeps the rest | spec FR-019, FR-020c, data model |
| The 15 s keepalive claim | Ships unverified, stated in the PR | research R3 |
| Topic names | Unchanged (`fairylights/fairylights_<12 hex>/…`) | contracts/mqtt-topics.md |
| HA setup | The owner sets it up before PR 5 | quickstart prerequisites |

Remaining note: `HOME_ASSISTANT_MQTT_INTEGRATION.md` (untracked, the owner's) still describes
WiFiManager fields for the settings and a `switch`. The spec and this plan supersede it; update
or retire it only on request. *Outcome (2026-12-23):* the owner deleted it after the release.
