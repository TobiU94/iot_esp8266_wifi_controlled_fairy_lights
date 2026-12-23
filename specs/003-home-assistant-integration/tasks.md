---
description: "Task list for feature 003: control the lamps from Home Assistant"
---

# Tasks: Control the Lamps from Home Assistant

**Input**: Design documents from `specs/003-home-assistant-integration/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md),
[data-model.md](data-model.md), [contracts/](contracts/), [quickstart.md](quickstart.md)

**Tests**: Required. Constitution Principle VI: core logic is test-first. Each test task
comes before its implementation task and must **fail for the intended reason**: a wrong
value or a missing call, not a compile error. Where a test needs new types, an earlier
task declares them with stubs.

**Organization**: Tasks are grouped by user story, in the order of the PR trajectory in
[plan.md](plan.md#trajectory). User Story 5's settings come first (PR 2), because every
other story needs a broker to connect to. The link rules of User Stories 1–4 are written
natively first (PR 3). The install notice (FR-016a), the one change to the update code, is
its own PR 4. The adapter and wiring of User Stories 1–4 come together in PR 5, because they
share one adapter.

| PR | Phases |
|---|---|
| PR 1 | Setup + Foundational part A (groundwork) |
| PR 2 | US5 part A: broker settings and the settings page |
| PR 3 | Foundational part B + US1, US2, US3, US4 link rules (natively only) |
| PR 4 | US3 part B: install notice (`OtaUpdater` → `IInstallListener`) |
| PR 5 | Adapter and wiring (US1–US4 on the lamp) |
| PR 6 | US5 part B: `/ha/status` |
| Release | Release and close |

## Format: `[ID] [P?] [Story] Description`

- **[P]**: can run in parallel (different files, no dependency on an unfinished task).
- **[Story]**: the user story from spec.md (US1–US5).

## Conventions for every task

- **Test runs:** run `pio test -e native` after each task, or one suite with
  `-f test_<name>`. Trust the exit status, and keep runs free of `GMOCK WARNING`
  (CLAUDE.md).
- **Code style:** Allman braces, 4-space indents, `#pragma once`, `I` prefix for
  interfaces, `_` prefix for members. Dependencies are injected as references that the
  class doesn't own. Core code (`lib/BrokerSettings/`, `lib/HaLink/`, `lib/HaStatusJson/`,
  `lib/HaSettingsPage/`) has no Arduino headers and no Arduino `String`; text is built with
  `snprintf` into caller-supplied buffers.
- **Times:** interval math is wrap-safe `uint32_t` subtraction on `IClock::millis()`. Ages in
  seconds come from a 64-bit uptime, accumulated as in `WifiSupervisor::refreshUptime()`
  (`lib/WifiSupervisor/WifiSupervisor.h`).
- **Mocks:** new contract mocks are used as `StrictMock` and honor the contract semantics in
  [contracts/core-boundaries.md](contracts/core-boundaries.md); put a one-line comment on each
  mocked method saying which semantics tests must respect.
- **Line endings:** before editing a file with CRLF line endings, convert it to LF. Stage
  only the intended files, and check with `git diff --ignore-cr-at-eol`.
- **Commits:** small Conventional Commits. A `refactor:` commit never contains a behavior
  change (Principle V).
- **PRs:** PR 1 is the spec branch `feature/003-home-assistant-integration` and carries the
  spec documents. PRs 2–6 each get their own branch from an up-to-date `develop`:
  `feature/003-home-assistant-integration-settings`, `-link`, `-install-notice`, `-adapter`
  and `-status`. Every
  PR targets `develop`, with the evidence template from CONTRIBUTING.md. The owner merges;
  Claude never does.
- **Evidence sizes:** every evidence task records the flash and RAM figures that
  `pio run -e nodemcuv2-release` prints, and their change against the baseline in research
  R13 (FR-018).
- **Secrets:** no task prints, logs, stores in a test fixture, commits or reports a real
  broker password. Tests use obvious dummy values (Principle IV, FR-022).

---

## Phase 1: Setup

- [X] T001 On `feature/003-home-assistant-integration`, commit the spec documents in
  `specs/003-home-assistant-integration/` (spec clarifications and the owner decisions of
  2026-12-21 as one `docs:` commit; plan, research, data model, contracts, quickstart and tasks
  as another), and rebase onto the
  current `develop`. Run `pio test -e native` and `pio run -e nodemcuv2-release`; note the test
  count, flash and RAM for the PR 1 description. Done 2026-12-21: commits `2db8661`,
  `6bd17ff`, pushed; native tests 277 of 277 passed; release build of `develop` `831fe7c`
  (no code change since): flash 503,473 of 1,044,464 bytes, RAM 36,328 of 81,920 bytes.
- [X] T002 Before T053 (the adapter PR): confirm with the owner that their HA has the Mosquitto
  add-on, the MQTT integration and a lamp user, and that the broker has a fixed IP address
  (owner decision 2026-12-21: set up before PR 5). Put the IP address (never the password)
  into the quickstart prerequisites. The other open items of the analysis are decided and
  recorded (plan "Owner Decisions after the Analysis").
  *Done 2026-12-22:* the owner set up the Mosquitto add-on, the MQTT integration (discovery on,
  prefix `homeassistant`), the lamp login and an observer login; broker `192.168.178.44:1883`,
  in the quickstart prerequisites.
---

## Phase 2: Foundational, part A: groundwork (PR 1)

**Purpose**: the identity and light contract that topics, IDs, the help page and the link
all depend on.

- [X] T003 Create `lib/Hal/ILightControl.h` with `ILightControl` (`turnOn()`, `turnOff()`, a
  virtual destructor) as in contracts/core-boundaries.md. Make `RelayController`
  (`lib/RelayController/RelayController.h/.cpp`) implement it with its existing methods
  (`override`). Commit as `refactor:`; all tests pass, release build succeeds.
- [X] T004 [P] Add `MockLightControl` (GoogleMock) to `test/mocks/MockHal.h`, and one test in
  `test/test_relay_controller/` that switches the relay through an `ILightControl&` and checks
  the pin writes and `lightsOn()`.
- [X] T005 [P] Declare `LampIdentity` in the new `lib/HaLink/LampIdentity.h` (data-model.md
  `LampIdentity.id`, `LampIdentity.suffix`, `LampIdentity.deviceName`) with a function that
  builds it from 6 MAC bytes, and a stub `.cpp` that returns empty strings.
- [X] T006 Write `test/test_lamp_identity/test_lamp_identity.cpp` (research R6): the exact ID,
  suffix and device name for a known MAC; lower case in the ID and upper case in the suffix;
  leading zero bytes kept (`00:0A:…`); the suffix equals the last 6 digits of the ID. The
  tests fail against the stub.
- [X] T007 Implement `lib/HaLink/LampIdentity.cpp` until T006 passes, filling data-model.md
  `LampIdentity.id`, `LampIdentity.suffix` and `LampIdentity.deviceName`.
- [X] T008 In `src/main.cpp`, read the station MAC (`WiFi.macAddress(uint8_t*)`) in `setup()`
  and build the `LampIdentity`. In `lib/LightWebServer/LightWebServer.h/.cpp`, take
  `const LampIdentity&` and put the suffix in the first help line ("Hello from ESP8266 WiFi
  Fairy Lights <suffix>!"); the help text becomes a buffer filled once in `begin()`
  (FR-003, FR-010, contracts/ha-http.md `GET /`).
- [X] T009 PR 1 evidence: native tests (count against T001), release build with sizes,
  board upload, on-device: `GET /` shows the suffix, and it matches the router name
  `ESP-<suffix>`; the other addresses answer as before. Open the PR to `develop` and report
  it to the owner.
  Done 2026-12-21: 282 of 282 native tests (277 + 1 relay + 4 identity); release build flash
  503,833 B (+360), RAM 36,472 B (+144; the help format moved to flash); uploaded by USB as
  0.6.0; `GET /` starts "Hello from ESP8266 WiFi Fairy Lights 7AD611!", the serial log shows
  `lamp: fairylights_bcddc27ad611`, and `/on`, `/off`, `/ota/version`, `/ota/config`,
  `/build/info`, `/wifi/status` and a 404 answer as before.

**Checkpoint**: identity exists and is visible; behavior otherwise unchanged.

---

## Phase 3: User Story 5, part A: set up the broker on the lamp (P2), PR 2

**Goal**: the owner can enter, view and change broker settings on `/ha/settings`; they are
stored safely and survive restarts. Nothing connects yet.

**Independent test**: quickstart §3 steps 1, 4, 5 (without the link) and §6 steps 2 and 6.

### Types

- [X] T010 [US5] Create `lib/BrokerSettings/BrokerSettingsDependencies.h` with
  `ISettingsStorage` (contracts/core-boundaries.md), and `lib/BrokerSettings/BrokerSettings.h`
  with `BrokerSettings` (data-model.md `BrokerSettings.address`, `BrokerSettings.port`,
  `BrokerSettings.user`, `BrokerSettings.password`, as fixed `char` arrays of 64, 64 and 128),
  the settings state (`Empty`, `Valid`, `Invalid`), `SettingsForm` (the four submitted fields
  as text), `SubmitResult` (`Saved`, `Unchanged`, `Invalid` with its message, `TooSoon`,
  `LimitReached`, `StorageFailed`) and `SettingsView`. The service constructor takes
  `ISettingsStorage&` and `const IClock&`. Declare the codec
  (`lib/BrokerSettings/BrokerSettingsCodec.h`, `encode`/`decode`, record size constant) and
  `BrokerSettingsService` (`lib/BrokerSettings/BrokerSettingsService.h`) with stub `.cpp`
  files.
- [X] T011 [P] [US5] Create `test/mocks/MockBrokerSettingsDependencies.h` with
  `MockSettingsStorage` (`read`, `write`).

### Tests (write first; they must fail)

- [X] T012 [US5] Write `test/test_broker_settings/test_broker_settings_codec.cpp` for the record
  layout (data-model.md "SettingsRecord"): offsets and size 267; little-endian port; CRC-32
  over bytes 0–262; round trip of settings at the maximum lengths; an erased sector (all
  `0xFF`) and a wrong magic decode as `Empty`; a flipped byte, a wrong version, a missing NUL
  terminator decode as `Invalid`.
- [X] T013 [US5] Write `test/test_broker_settings/test_broker_settings_validation.cpp` for
  every rule of data-model.md "Validation" (`BrokerSettings.address`, `BrokerSettings.port`,
  `BrokerSettings.user`, `BrokerSettings.password`), each with its exact message: valid IP and
  host names; empty address; 63 vs. 64 chars for address and user, 127 vs. 128 for the
  password; leading or trailing `.`/`-`; `homeassistant.local` (research R8); port `0`, `1`,
  `65535`, `65536`, `abc`, empty; control characters in user and password; a password with an
  empty user.
- [X] T014 [US5] Write `test/test_broker_settings/test_broker_settings_service.cpp` with
  `StrictMock<MockSettingsStorage>`:
  - `load()`: `Empty`, `Valid`, `Invalid` (from T012 cases), and a stored record whose values
    fail validation gives `Invalid`; `revision()` changes only when the result differs from
    the one held before, so re-reading the same invalid record leaves it unchanged
    (data-model.md "Revision").
  - `submit()` merge rules (data-model.md "Merging"): empty password with the same user keeps
    it; with an empty user drops it; with a different user and a stored password is
    `Invalid` with the "enter the password for the new user" message and no `write()`; with a
    user and no stored password (first save) is saved without a password; an empty address saves "off" and
    keeps port, user and password.
  - Save limits (data-model.md "Save limits", `FakeClock`): the first submit after
    construction is written at once; the same settings again → `Unchanged`, no `write()`,
    `retryRequests()` changed, `revision()` not; a change 9.999 s after the last save →
    `TooSoon`, at 10 s → `Saved`; an `Unchanged` submit within 10 s → `TooSoon` and no retry
    request; the 20th write succeeds and the 21st change → `LimitReached`; a `StorageFailed`
    write counts toward the 20; invalid forms count toward neither limit; a new service
    instance (a restart) starts from zero.
  - `submit()` invalid: no `write()` call, settings and revision unchanged (FR-020c).
  - `submit()` with `write()` returning false: `StorageFailed`, settings and revision
    unchanged.
  - `view()` never contains the password, only whether one is stored (FR-020b, FR-022).
- [X] T015 [P] [US5] Declare `formatSettingsPage(...)` and `HaSettingsPage::BUFFER_SIZE` in
  the new `lib/HaSettingsPage/HaSettingsPage.h` with a stub, then write
  `test/test_ha_settings_page/test_ha_settings_page.cpp` (contracts/ha-http.md
  `GET /ha/settings`): form `method="post"` to `/ha/settings` with the four field names; values
  from `SettingsView`; `<`, `>`, `&`, `"`, `'` in address and user are escaped (research R8);
  the password input has no `value`; the "stored; leave empty to keep" or "none stored" note;
  the message line; the link-state line; the longest page fits `BUFFER_SIZE` and a too-small
  buffer returns false.

### Implementation

- [X] T016 [US5] Implement `lib/BrokerSettings/BrokerSettingsCodec.cpp` and the validation in
  `lib/BrokerSettings/BrokerSettings.cpp` until T012 and T013 pass: the record layout of
  data-model.md "SettingsRecord", and the limits of data-model.md `BrokerSettings.address`,
  `BrokerSettings.port`, `BrokerSettings.user` and `BrokerSettings.password`.
- [X] T017 [US5] Implement `lib/BrokerSettings/BrokerSettingsService.cpp` until T014 passes:
  merging, the revision and retry request counters, and the save limits (data-model.md
  "Merging", "Revision", "Save limits").
- [X] T018 [P] [US5] Implement `lib/HaSettingsPage/HaSettingsPage.cpp` until T015 passes.
- [X] T019 [P] [US5] Create `lib/Esp8266Ha/Esp8266SettingsStorage.h/.cpp` implementing
  `ISettingsStorage` with the core `EEPROM` library (research R7): `begin(record size)`, copy,
  `commit()` on write, `end()` after each operation so the RAM buffer is freed. Header comment:
  verification route quickstart §3 steps 4–5 and §9, unverified until then.
- [X] T020 [US5] In `lib/LightWebServer/LightWebServer.h/.cpp` (contracts/ha-http.md):
  - take `BrokerSettingsService&`;
  - `GET /ha/settings` → `formatSettingsPage` into a `static` buffer, link line "HA link: not
    available in this firmware yet";
  - `POST /ha/settings` → map the four form arguments into `SettingsForm` (missing = empty),
    call `submit()`, answer with the page and its message: 200 for `Saved` and `Unchanged`,
    400 for `Invalid`, 429 for `TooSoon` and `LimitReached`, 500 for `StorageFailed`
    (contracts/ha-http.md);
  - any other method → 405;
  - on `Saved`, log `[ha <ms>] settings saved: address <a>, port <p>, user <u>` (FR-021a),
    never the password;
  - help text: the two `/ha/settings` lines.
- [X] T021 [US5] In `src/main.cpp`, construct `Esp8266SettingsStorage` and
  `BrokerSettingsService` (with `systemClock`), call `load()` in `setup()`, and pass the
  service to the web server.
- [X] T022 [US5] README: the settings page, what it stores, that it's unauthenticated and the
  broker connection will be unencrypted (spec "Network exposure", known limitations), and
  that the link itself comes in a later release.
- [X] T023 [US5] PR 2 evidence, per quickstart: native tests, release build with sizes, board
  upload, on-device §3 steps 1, 4, 5 (save, reopen, password field empty, survives an RTS
  reset and a USB re-flash) and §6 steps 2, 6 and 7 (invalid forms, `<script>` shown as text,
  the wear limits; the "reconnecting now" part of step 7 waits for PR 5).
  Grep the serial log for the dummy password (§8 step 1, partial). Open the PR and report it.
  Done 2026-12-21: 341 of 341 native tests (+50 settings, +9 page); release build flash
  510,553 B (+6,720 against PR 1), RAM 39,400 B (+2,928; the page buffer is allocated per
  request); uploaded by USB as 0.6.0. On-device: §3 step 1; §3 steps 4–5 without HA (save,
  reopen with the password field empty and "stored", an unchanged save writes nothing, the
  settings survived an RTS reset and a USB re-flash); §6 step 2 (all eight invalid forms
  refused with their message, 127-character password accepted), step 6 (`<script>` escaped),
  step 7 (a change within 10 s → 429, write 21 → 429, an unchanged save still answered, saving
  worked again after an RTS reset); clearing the address kept port, user and password, clearing
  the user dropped the password; PUT, DELETE, PATCH → 405; every save logged, the dummy
  password in no log line or page. One boot's update check failed once (`connection failed`)
  and its retry 60 s later succeeded; 5 of 5 HTTPS fetches by `/ota/status` alternated with
  settings pages succeeded. Deviation: while the link is missing, the page says "Saved." and
  "No changes; nothing saved" instead of the contract's texts, which promise a connection;
  T056 restores them.

**Checkpoint**: settings can be entered and survive restarts; no broker traffic yet.

---

## Phase 4: Foundational, part B: link contracts and skeleton (PR 3)

**Purpose**: the types every link story's tests need.

- [X] T024 Create `lib/HaLink/HaLinkDependencies.h` with `IBrokerClient`,
  `IBrokerMessageHandler`, `ConnectResult` (`Connected`, `Unreachable`, `LoginRefused`) and
  `ConnectOptions` (contracts/core-boundaries.md). Plain C++, no Arduino headers.
- [X] T025 [P] Create `test/mocks/MockHaDependencies.h` with `MockBrokerClient`. `poll()` is
  mocked so a test can deliver one message to the handler (an `Invoke` helper), matching the
  contract's "at most one packet".
- [X] T026 [P] Create `include/ha_config.h` with namespace `HaConfig` and data-model.md
  "LinkTimes" (`LinkTimes.RETRY_FIRST_MS`, `LinkTimes.RETRY_MAX_MS`, `LinkTimes.SLOW_RETRY_MS`,
  `LinkTimes.KEEPALIVE_S`, `LinkTimes.CONNECT_TIMEOUT_MS`, `LinkTimes.REPLY_TIMEOUT_S`), each
  overridable with `-D HA_<NAME>` like `include/wifi_config.h`, with a comment pointing to
  FR-015 and research R2/R3.
- [X] T027 Create `lib/HaLink/HaLink.h/.cpp` with these types and a skeleton that compiles:
  `LinkPhase` (`Off`, `Connecting`, `Connected`, `Failing`), `LinkReason`, `LinkEvent`
  (data-model.md "LinkEvent"), `LinkStatus` (data-model.md `LinkStatus.state`,
  `LinkStatus.reason`, `LinkStatus.failuresInARow`, `LinkStatus.connectedForSeconds`,
  `LinkStatus.lastUpSecondsAgo`, `LinkStatus.broker`; null when Off or the settings are
  invalid), `LinkTimes`, `NetworkInfo` (joined, address text), and `HaLink` with the constructor of contracts/core-boundaries.md, `begin()`,
  `tick()` returning `None`, `status()`. `HaLink` implements `IBrokerMessageHandler`.
- [X] T028 Declare `lib/HaLink/HaMessages.h` (topic builders for the four topics of
  contracts/mqtt-topics.md, `formatDiscoveryConfig(...)`, `HaMessages::CONFIG_BUFFER_SIZE`)
  with stubs.
- [X] T029 Create `test/test_ha_link/test_ha_link.cpp` with a fixture: `StrictMock`s for the
  broker client and settings storage, a real `BrokerSettingsService` loaded with dummy
  settings (built with the same `FakeClock`), `StrictMock<MockLightControl>`, `FakeLightState`,
  `FakeClock`, a fixed
  `LampIdentity`, short test times. One smoke test constructs the link. Suite passes.

---

## Phase 5: User Story 1: switch a lamp from HA (P1) 🎯 MVP, PR 3

**Goal**: with valid settings the lamp connects, announces itself as an on/off light, and
follows HA's commands.

**Independent test** (natively): from `begin()` with valid settings, the first tick connects
and announces; a command message switches the relay.

### Tests (write first; they must fail)

- [X] T030 [US1] Write `test/test_ha_messages/test_ha_messages.cpp` (contracts/mqtt-topics.md,
  research R5): exact topics for a known ID; the exact discovery JSON for a known identity,
  version and address (no whitespace, abbreviated keys, `"name":null`, no `obj_id`, no
  brightness or color keys, the `mdl` text, `cu` = `http://<address>/`); JSON escaping of `"` and `\` in the
  version; the longest payload (64-char version, 15-char address) fits `CONFIG_BUFFER_SIZE`;
  a too-small buffer returns false.
- [X] T031 [US1] In `test/test_ha_link/test_ha_link.cpp`, tests for the first connect
  (data-model.md "Transitions", FR-001, FR-004):
  - valid settings, joined: the first tick calls `connect()` with the settings, client ID
    `LampIdentity.id`, will topic and keepalive from `LinkTimes.KEEPALIVE_S`; returns
    `Connected`;
  - then, in this order (`InSequence`): empty retained publish on the command topic (research
    R4), subscribe to the command topic and `homeassistant/status`, config, `online`, state —
    the last three retained;
  - not joined: no call at all;
  - status after connect: `connected`.
- [X] T032 [US1] In `test/test_ha_link/test_ha_link.cpp`, tests for commands (FR-005, FR-008,
  FR-023): `ON` calls `turnOn()` and returns `Command(on)`; `OFF` likewise; a message on
  another topic is ignored; `on`, `ON ` and an empty payload call nothing and return
  `CommandIgnored` with the length, and the next tick re-publishes the state; one message per
  tick.

### Implementation

- [X] T033 [US1] Implement `lib/HaLink/HaMessages.cpp` until T030 passes.
- [X] T034 [US1] Implement `begin()`, the `Connecting` → `Connected` path with the connect
  sequence, and command handling in `lib/HaLink/HaLink.cpp`, until T031 and T032 pass.

**Checkpoint**: the core connects, announces and obeys commands.

---

## Phase 6: User Story 2: HA shows what the lamp was last told (P1), PR 3

**Goal**: every switch, whatever its source, is reported; HA's restart triggers a full
re-announce.

### Tests (write first; they must fail)

- [X] T035 [US2] In `test/test_ha_link/test_ha_link.cpp`, tests for reports (FR-006, FR-007,
  research R9): `FakeLightState.on` flipped (as a web switch would) → the next tick publishes
  `ON`, retained, and returns `StateReported(on)`; no change → no publish; a failed publish
  (`false`) → retried on the next tick; a repeated `ON` command while on → no new report
  (edge case "Repeated on").
- [X] T036 [US2] In `test/test_ha_link/test_ha_link.cpp`, tests for HA's start-up message
  (FR-004, SC-008): `online` on `homeassistant/status` → config, `online` and state are
  published again and the tick returns `Reannounced`; any other payload there → nothing.
- [X] T037 [US2] Invariant test in `test/test_ha_link/test_ha_link.cpp`: across connect, loss,
  reconnect and settings changes, `turnOn()`/`turnOff()` are called only for a command
  (StrictMock fails otherwise) (FR-012).

### Implementation

- [X] T038 [US2] Implement the state comparison, forced reports and the re-announce in
  `lib/HaLink/HaLink.cpp`, until T035–T037 pass and all earlier tests still pass.

---

## Phase 7: User Story 3: see in HA when a lamp can't be reached (P2), PR 3

**Goal**: losses are noticed, the lamp reconnects on its own with the backoff, and a
deliberate disconnect says `offline` first.

### Tests (write first; they must fail)

- [X] T039 [US3] In `test/test_ha_link/test_ha_link.cpp`, tests for losses (data-model.md
  "Transitions"): `isConnected()` false while `Connected` → `Connecting(lost)`, attempt on the
  next tick, no publish of `offline` (the broker's will does that); not joined while
  `Connected` → `Connecting(Wi-Fi lost)`, no attempts until joined; joined again → attempt at
  once, also from `Failing` before its retry is due (research R12); after a rejoin the config
  carries the new address.
- [X] T040 [US3] In `test/test_ha_link/test_ha_link.cpp`, tests for the backoff of
  `unreachable` (FR-015, `LinkTimes.RETRY_FIRST_MS`, `LinkTimes.RETRY_MAX_MS`): waits 5, 10,
  20, 30, 30 s, with each boundary checked at −1 ms and at the time; only the first failure
  returns `Failing(unreachable)`, later ones `None` (FR-021a); `LinkStatus.failuresInARow`
  counts; a connect resets it; clock wrap-around during a wait.
- [X] T041 [US3] In `test/test_ha_link/test_ha_link.cpp`, tests for the status times
  (`LinkStatus.connectedForSeconds`, `LinkStatus.lastUpSecondsAgo`): null before the first
  connect; `connectedForSeconds` while connected; `lastUpSecondsAgo` after a loss; both from
  the 64-bit uptime.

### Implementation

- [X] T042 [US3] Implement losses, the Wi-Fi input, the backoff and the status times
  (data-model.md `LinkStatus.state`, `LinkStatus.reason`, `LinkStatus.failuresInARow`,
  `LinkStatus.connectedForSeconds`, `LinkStatus.lastUpSecondsAgo`, `LinkStatus.broker`) in
  `lib/HaLink/HaLink.cpp`, until T039–T041 pass and all earlier tests still pass.

---

## Phase 8: User Story 4: the lamp keeps working without HA (P1), PR 3

**Goal**: no settings means no attempts; wrong logins and invalid settings retry slowly;
settings changes take effect at once and leave HA's device in place.

### Tests (write first; they must fail)

- [X] T043 [US4] In `test/test_ha_link/test_ha_link.cpp`, tests for the off and invalid
  states (FR-017, FR-015, `LinkTimes.SLOW_RETRY_MS`): `Empty` settings → `Off`, no call on the
  client in an hour of ticks (StrictMock); `Invalid` → `Failing(settingsInvalid)`, re-read
  after 300 s (not at 299.999 s); re-reading the same invalid record keeps `Failing`, raises
  `failuresInARow`, and returns no event; `Connecting` once the record is valid;
  `LoginRefused` → `Failing(loginRefused)`, next attempt after 300 s, then
  `Failing(unreachable)` returns an event because the reason changed.
- [X] T044 [US4] In `test/test_ha_link/test_ha_link.cpp`, tests for settings changes
  (FR-020d, Q5, research R5): a new revision while connected → `offline` published retained,
  `disconnect()`, then `Connecting(settings changed)` and an attempt on the next tick,
  failures reset; new settings `Empty` → `offline`, `disconnect()`, `Off`, no attempts, and the
  config is **not** deleted; a new revision while `Failing` with a long wait → attempt at
  once; a retry request (`Unchanged` submit) while `Failing` → `Connecting(retry requested)`
  and an attempt at once, while `Connected` → nothing; the password never appears in a
  `LinkEvent` or `LinkStatus` (check every string field against the dummy password).

### Implementation

- [X] T045 [US4] Implement `Off`, the slow retries, the settings revision and retry request
  handling and the deliberate disconnect in `lib/HaLink/HaLink.cpp` (data-model.md
  `LinkStatus.state`, `LinkStatus.reason`, `LinkStatus.failuresInARow`, `LinkStatus.broker`),
  until T043–T044 pass and every earlier
  link test still passes. Keep `tick()` free of loops and allocation, one action per tick
  (Principle VIII).
- [X] T046 [US4] PR 3 evidence (no `src/main.cpp` change): native tests (count against T001),
  release build with sizes. The link isn't wired, so the firmware behaves as after PR 2: say
  so, and state that no board upload or on-device check applies. Open the PR and report it.
  Done 2026-12-22: 397 of 397 native tests (+10 messages, +46 link); release build flash
  510,553 B, RAM 39,400 B, unchanged against PR 2 (the link isn't linked into the firmware yet).
  As built: `tick()` tracks the Wi-Fi first on every tick, so a tick that returns a held-back
  event doesn't hide a rejoin; a rejoin doesn't cut the 300 s re-read of invalid settings
  short; when settings change while connected, `offline` is published in every case,
  including the unreachable "new settings Invalid" row.

**Checkpoint**: every link rule of US1–US4 is under native test.

---

## Phase 9: User Story 3, part B: HA sees the lamp go offline for an install (P2), PR 4

**Goal**: right before an install, the lamp tells HA it's unavailable; after a failed install it
reconnects (FR-016a, research R11).

**Independent test** (natively): an `OtaUpdater` with an update available calls the listener
once, before the installer; `HaLink` publishes `offline` and disconnects inside the call.

### Types

- [X] T047 [US3] Create `lib/Hal/IInstallListener.h` (planned in `lib/OtaUpdater/`; moved so the
  link's tests don't build the updater library) with `IInstallListener`
  (`installStarting()`, contracts/core-boundaries.md), include it from
  `lib/OtaUpdater/OtaDependencies.h`, and add `MockInstallListener` to
  `test/mocks/MockOtaDependencies.h`.
  Add `IInstallListener&` to the `OtaUpdater` constructor (`lib/OtaUpdater/OtaUpdater.h/.cpp`),
  stored but not called yet. Update the fixture in `test/test_ota_updater/test_ota_updater.cpp`
  with a `StrictMock<MockInstallListener>` (CLAUDE.md); nothing calls it yet, so every
  existing test passes unchanged without expectations. In
  `src/main.cpp` pass a do-nothing listener (a small class in `main.cpp`). Commit as
  `refactor:`; all tests pass, release build succeeds.

### Tests (write first; they must fail)

- [X] T048 [US3] In `test/test_ota_updater/test_ota_updater.cpp`, with a `StrictMock` listener in
  a new fixture: `installStarting()` is called exactly once and before the installer's install
  call (`InSequence`), on the automatic path and on `checkForUpdateNow()`; not called when no
  update is available, when the version lookup fails or is invalid, or while an update waits for
  the lights to go off; called again for a later install attempt after a failed one.
- [X] T049 [US3] In `test/test_ha_link/test_ha_link.cpp`, tests for `installStarting()`
  (data-model.md "Transitions"): while `Connected`, `offline` retained and `disconnect()` inside
  the call (`InSequence`), then the next tick returns `Connecting(install)` and attempts at once
  (the failed-install case); while `Off`, `Connecting` or `Failing`, no client call and no event.

### Implementation

- [X] T050 [US3] Call the listener in `OtaUpdater::install()` (`lib/OtaUpdater/OtaUpdater.cpp`),
  right before the installer, until T048 passes. Existing `OtaUpdater` tests that install now
  get an `EXPECT_CALL(listener, installStarting())` (the `StrictMock` fails them otherwise);
  every other existing test stays unchanged and passes.
- [X] T051 [US3] Implement `HaLink::installStarting()` and the held-back event in
  `lib/HaLink/HaLink.cpp`, until T049 passes and every earlier link test still does.
- [X] T052 [US3] PR 4 evidence: native tests (count against T001), release build with sizes,
  board upload, and on-device one update check with no newer release (debug build,
  `OTA_CHECK_INTERVAL_MS=300000`): the check runs and logs as before. The listener does nothing
  yet, so the firmware behaves as before; state that the full update cycle is the release's
  (quickstart §9, Principle III), and that the failed-install reconnect is verified natively
  only. Open the PR and report it.
  Done 2026-12-22: 406 native tests pass (397 + 6 updater + 3 link); release build flash
  510,625 B, RAM 39,416 B. Uploaded by USB as a release build with `FIRMWARE_VERSION=0.6.0`
  instead of the debug build, because the debug build reports version `debugBuild` and would
  install v0.6.0 at once. The boot check failed once (`connection failed`, as in PR 2); the retry
  60 s later reported `upToDate`. `/`, `/ha/settings` and `/wifi/status` answer as before.

**Checkpoint**: the update code notifies before installing; nothing visible changes yet.

---

## Phase 10: Adapter and wiring: US1–US4 on the lamp, PR 5

- [X] T053 [US1] Add `knolleary/PubSubClient@2.8` (exact pin, with a comment on research R1–R3)
  to `lib_deps` in `platformio.ini`.
- [X] T054 [US1] Create `lib/Esp8266Ha/Esp8266BrokerClient.h/.cpp` implementing `IBrokerClient`
  (contracts/core-boundaries.md):
  - a member `WiFiClient` with `setTimeout(LinkTimes.CONNECT_TIMEOUT_MS)`, and a
    `PubSubClient` with `setSocketTimeout(LinkTimes.REPLY_TIMEOUT_S)`,
    `setKeepAlive(LinkTimes.KEEPALIVE_S)` and `setBufferSize(HaMessages::CONFIG_BUFFER_SIZE +
    5 + 2 + the length of the config topic)` (MQTT fixed header and topic length field),
    checked once at start;
  - `connect()`: server from `BrokerSettings.address` (IP or name) and `BrokerSettings.port`;
    login only if `BrokerSettings.user` isn't empty; will as in contracts/mqtt-topics.md;
    clean session; map `state()` to `ConnectResult` (CONNACK 3 and timeouts → `Unreachable`;
    1, 2, 4, 5 → `LoginRefused`);
  - `poll()` calls `loop()` once and forwards a PUBLISH to the handler;
  - header comment: the blocking bounds of research R2 and the verification route
    (quickstart §3, §5, §6 step 1, §7), unverified until then. Never logs the password.
- [X] T055 [US1] In `src/main.cpp` (research R11, R12):
  - construct `Esp8266BrokerClient` and `HaLink` (with `relay` as `ILightControl` and
    `ILightState`, `buildInfo.firmwareVersion`, the identity, `HaConfig` times) **before**
    `otaUpdater`, and pass `haLink` to `otaUpdater` as its `IInstallListener` instead of the
    do-nothing listener of T047; `begin()` in `setup()` after the settings `load()`;
  - in `loop()`, inside the after-first-join block, call
    `haLink.tick({wifiStation.isJoined(), address})` after `webServer.handleClient()` and
    before `otaUpdater.tick()`, where `address` is `WiFi.localIP()` written into a 16-byte
    `char` buffer (`IPAddress::toString()` copied, or the four octets with `snprintf`);
  - log each `LinkEvent` as `[ha <ms>] …` (FR-021a, FR-013b); never a payload or the password.
- [X] T056 [US2] In `lib/LightWebServer/LightWebServer.cpp`, log web switches as
  `[light <ms>] /on -> on` and `[light <ms>] /off -> off` (FR-013b). Replace the settings page's
  "not available" line with the link state from `HaLink::status()` (take `const HaLink&`), and
  restore the contract's save messages ("Saved. The lamp connects within a minute.", "No
  changes; reconnecting now"; PR 2 used texts without a promise of a connection).
- [X] T057 [US1] Firmware builds: `pio run -e nodemcuv2-release` and a debug build with
  `OTA_CHECK_INTERVAL_MS=300000`. Fix warnings. Record sizes against research R13 (FR-018).
  Done 2026-12-22: release flash 519,225 B, RAM 40,636 B; debug flash 551,829 B, RAM 40,848 B;
  no warnings outside PubSubClient's own source (one sign-compare in `publish_P`). Heap on the
  lamp in research R13. The unchanged-save message with no address is "No changes; the HA
  link is off" (contracts/ha-http.md). Without a broker, already checked on the lamp: §2 steps
  1, 3, 4 (only `Off` at start; endpoints as before) and §7 step 3 (an attempt against a
  silent host blocked 303 ms; one `Failing` line over 90 s of retries; web answers ≤ 0.15 s).
- [X] T058 [US1] On-device, quickstart §2 (no settings: unchanged; SC-006) and §3 steps 2–3, 6
  (connects within 60 s; the HA device appears with name, version and link; SC-001, FR-003).
- [X] T059 [US1] On-device, quickstart §4 steps 1 and 3–5 (20 HA switches from the serial
  log, SC-002; unknown payload; repeated on; retained command deleted, FR-009). Record the end
  to end times seen in HA (FR-013b).
- [X] T060 [US2] On-device, quickstart §4 step 2 (20 web switches, SC-003) and §5 steps 2 and 4
  (lights off after a power cycle; HA restart, SC-008).
- [X] T061 [US3] On-device, quickstart §5 steps 1, 3, 5 (power cut ≤ 60 s, SC-004; broker
  stopped and back; Wi-Fi loss).
- [X] T062 [US4] On-device, quickstart §6 steps 1, 3, 4 (wrong password with slow retries;
  another broker; clearing the address leaves the HA device, Q5), §6 step 7's "reconnecting
  now" part, and §7 steps 1 and 3 (link
  survives an update check; a command during the check is applied after it; ≤ 0.3 s per
  attempt against a host that's off). If §7 step 1 shows the link dropping during a normal
  check, re-check research R3 before going on.
- [X] T063 [US4] README: Home Assistant section (what the owner sets up: Mosquitto add-on, an HA user
  with write access to the command topic, the broker's IP address rather than `.local`), the
  behavior, and known limitations: unencrypted broker connection; unauthenticated settings
  page and its wear limits (FR-020f); Wi-Fi delays outside the lamp's limits; update checks
  over 15 s may show the lamp unavailable; during an install the lamp shows unavailable and
  commands sent then are lost; answers can take up to 1.6 s while a broker accepts the
  connection but doesn't answer (FR-013).
- [X] T064 [US1] PR 5 evidence, per quickstart: native tests, both builds with sizes, board upload,
  on-device T058–T062 and §8 (no password in the log, broker capture or `firmware.bin`), each
  labeled. State that OTA wasn't exercised, that §7 step 2 (one hour) comes with the release,
  and that the 15 s case of research R3 is unverified (owner decision 2026-12-21).
  Open the PR and report it.

On-device results, 2026-12-22 (lamp ESP-7AD611, release build as 0.6.0 by USB, HA with the
Mosquitto add-on at 192.168.178.44; serial log and a broker recording with a separate
`observer` login):

- T058: §2 passed (only `Off` at start, endpoints as before); §3: connected 0.3 s after the save
  and 0.39 s after boot; the HA device appeared with name, model text, firmware 0.6.0 and the
  link.
- T059: 20 of 20 commands on the command topic (sent by the observer, as HA sends them, plus
  the owner's switches in HA) switched and were reported 1–2 ms later on the lamp; broker round
  trip median 8 ms, maximum 121 ms. `FOO` ignored and the state re-reported; `ON` twice applied.
  A retained `ON` left while the lamp was away was deleted on connect and not applied.
- T060: 20 of 20 web switches, end to end median 64 ms, maximum 122 ms, each reported ≤ 2 ms after
  the switch. Lights off and `OFF` reported after a restart. HA restart (real, by the owner, and
  simulated with `homeassistant/status online`): announced again within 0.1 s.
- T061: power cut simulated by holding the chip in reset 70 s: `offline` from the broker 46 s
  after (SC-004). Broker stopped 1.5 min: one `Failing (unreachable)` line, web switches applied,
  reconnected by itself after the start.
- T062: wrong password → `Failing (login refused)`; unchanged save → an attempt at once; right
  password → connected; clearing the address → `offline`, the HA config kept (Q5); address
  again → connected with the kept login, lights unchanged. An update check of 3.2 s while
  connected kept the link; a command sent during it was applied right after. An attempt against
  a silent host blocked 0.3 s.
- §8: the password used on the lamp appears in no serial log line, broker message or settings
  page.
- Fixed from these checks: the settings page showed the old link state right after a save, and
  promised a reconnect for an unchanged save while connected.
- Not run: Wi-Fi loss while connected (§5 step 5; native tests only); a second broker (§6 step 3);
  a real power cut (reset held instead, the same for the broker); OTA (with the release); §7 step
  2, one hour (with the release); the 15 s case of research R3 (unverified, owner decision).

**Checkpoint**: Stories 1–4 work on the lamp; `develop` could be released here.

---

## Phase 11: User Story 5, part B: check the link on the lamp (P2), PR 6

**Goal**: `/ha/status` says whether the HA link works and, if not, why.

**Independent test**: quickstart §2 step 2 and §6 step 5.

### Tests (write first; they must fail)

- [X] T065 [US5] Declare `formatHaStatusJson(const LinkStatus&, char*, std::size_t)` and
  `HaStatusJson::BUFFER_SIZE` in the new `lib/HaStatusJson/HaStatusJson.h` with a stub, following
  `lib/WifiStatusJson/WifiStatusJson.h`.
- [X] T066 [US5] Write `test/test_ha_status_json/test_ha_status_json.cpp` (contracts/ha-http.md
  `GET /ha/status`): the exact body for each state; `LinkStatus.reason`,
  `LinkStatus.connectedForSeconds`, `LinkStatus.lastUpSecondsAgo` and `LinkStatus.broker` as
  `null` where the data model says; JSON escaping in the address; the longest reply (63-char
  address, maximum counters) fits; a too-small buffer returns false; no user or password field
  exists.

### Implementation

- [X] T067 [US5] Implement `lib/HaStatusJson/HaStatusJson.cpp` until T066 passes, writing
  data-model.md `LinkStatus.state`, `LinkStatus.reason`, `LinkStatus.failuresInARow`,
  `LinkStatus.connectedForSeconds`, `LinkStatus.lastUpSecondsAgo` and `LinkStatus.broker`.
- [X] T068 [US5] In `lib/LightWebServer/LightWebServer.h/.cpp`: `GET /ha/status` (GET only) →
  `formatHaStatusJson` into a `static` buffer, 500 if it doesn't fit; help text line
  (contracts/ha-http.md `GET /`).
- [X] T069 [US5] README endpoint list: `/ha/settings` and `/ha/status`, with what each exposes
  and that they are unauthenticated (Principle IV). CLAUDE.md: the new contracts, core modules,
  formatters, adapters and mocks in the architecture table.
- [X] T070 [US5] PR 6 evidence: native tests, builds with sizes, board upload, on-device quickstart §2
  step 2, §6 step 5 (each state), §8 (no secret in the reply). Open the PR and report it.
  Done 2026-12-22: 416 native tests (406 + 10 formatter tests, seen failing against a stub);
  release flash 520,577 B, RAM 41,516 B. On the lamp: `connected` (with broker and time),
  `failing`/`unreachable` (silent host; failures and `lastUpSecondsAgo` set), `off` (`broker`
  null), `connected` again; `POST /ha/status` 404; help line present; no user or password in the
  reply. Not produced on the lamp: `loginRefused` (would overwrite the owner's stored password),
  `settingsInvalid` (needs a damaged record), `connecting` (lasts milliseconds); all three
  pinned by the native tests.

---

## Phase 12: Release and close

- [X] T071 Open the release PR `develop` → `main` with `#minor` in the title. Its description
  records the candidate's on-device checks: quickstart §7 step 2 (one hour without a broker,
  SC-005) and §9 step 1 (the update path with the link active, HA showing the lamp unavailable
  when the install starts, labeled as an OTA update, Principle III; FR-016a). State anything not run.
  *Done 2026-12-23, release PR #90 (`develop` 1890a4d, times UTC):* native 416/416, release
  build flash 520,577 B, RAM 41,516 B. **§7 step 2**: broker port refusing for 61 min (a port on
  the HA host where nothing listens, standing in for a stopped broker), restart at its start:
  the start-up check completed in 3.9 s (`upToDate`); 60/60 `/on` `/off` answered and switched;
  one `Failing (unreachable)` line, 127 quiet retries; reconnected 30 ms after the port was set
  back. End to end, 23 of 60 requests took 1.0–8.0 s; a temporary probe (not committed) showed
  `loop()` never paused over 3 ms and an attempt took at most 66 ms, so the delay is on the
  network path (FR-013b: recorded, not pass/fail). **§9 step 1**: 1890a4d as `0.5.0` connected
  0.4 s after start, the broker got `offline` at the install start (15:28:07.263), the lamp
  installed `v0.6.0` by OTA and restarted. Not run: the router lockout and power cycle (spec 004
  path, unchanged), the HA screen during the install.
- [X] T072 After the owner merges: open the back-merge PR `main` → `develop`. Run quickstart §9
  step 2 (the lamp updates to the release by itself and re-appears in HA with the new version,
  settings kept) and record it there and in this file. Note §9 step 3 (SC-009 in full) for the
  next release.
  *Done 2026-12-23, back-merge PR from `feature/sync-main-into-develop-v0.7.0`:* release run
  51436169915 printed all release checks `OK` (version `0.7.0`, tag unused, image contains it,
  `version.txt` matches). **§9 step 2**: the test lamp on `v0.6.0` (settings still in flash)
  installed `v0.7.0` by OTA after `/ota/check-now` at 21:02:33; at 21:03:16 it connected with the
  stored login, cleared the command topic and re-announced the same unique ID
  `fairylights_bcddc27ad611`, "Fairy Lights 7AD611", `sw` `0.7.0`, `online`, `OFF`.
  `/build/info` `0.7.0` / `01c97c8`; `/ha/status` connected; `/ha/settings` kept address, port,
  user and the stored password; `/ota/status` `upToDate`. Not checked: the name and room in HA's
  screen (same unique ID, so HA keeps them). **Open for the next release with the link (§9 step
  3, SC-009 in full):** a lamp on `v0.7.0` with the link active installs it and re-appears in HA.
- [X] T073 Tick the tasks in this file with their results; set the spec's status to released.
  Report to the owner that the backlog note `feature_backlog/home_assistant_diagnostics.md` can
  start now, that finding C7 is partly addressed (the meaning of MQTT commands is core logic;
  web routes still aren't), and that `HOME_ASSISTANT_MQTT_INTEGRATION.md` is superseded. Those
  files are untracked and the owner's: edit them only if asked.
  *Done 2026-12-23* in the back-merge PR; reported to the owner there.

---

## Dependencies and execution order

```text
T001 ─> Part A (T003–T009) = PR 1 ─> US5a settings (T010–T023) = PR 2
                                               │
          Part B (T024–T029) ─> US1 (T030–T034) ─> US2 (T035–T038) ─> US3 (T039–T042) ─> US4 (T043–T046) = PR 3
                                                                                                │
                                                          US3b install notice (T047–T052) = PR 4
                                                                                                │
                                          T002 (HA ready) ─> Adapter + wiring (T053–T064) = PR 5
                                                                                                │
                                                          US5b /ha/status (T065–T070) = PR 6
                                                                                                │
                                                                       Release (T071–T073)
```

- PR 3 needs PR 2 (the link reads `BrokerSettingsService`). US2–US4 build on the US1 state
  machine in the same file, so they run in sequence.
- PR 4 needs PR 3 (`HaLink` implements the listener). PR 5 needs PR 4 (it passes the link to
  `OtaUpdater`) and T002 (the owner's HA).
- PR 6 needs `LinkStatus` from PR 3, not the adapter; it can go before PR 5 if the owner
  prefers.
- Within a phase, a test task always comes before its implementation task.

## Parallel opportunities

- T004 and T005 alongside T003.
- T011 alongside T010; T015 alongside T012–T014; T018 and T019 alongside T016–T017.
- T025 and T026 alongside T024.
- T030 (messages) alongside T031–T032 (link) as test writing; T033 alongside T034.
- T048 (`OtaUpdater`) alongside T049 (`HaLink`), and T050 alongside T051: different files.
- T065–T067 (pure formatter) alongside Phase 10, on a separate branch.

## Implementation strategy

- **MVP**: PRs 1–5 (US1–US4 plus settings and the install notice). The lamp appears in HA,
  follows commands, reports web switches, shows as unavailable (also during installs), and
  keeps working without a broker. It could be released on its own.
- **Increment 2**: PR 6 (`/ha/status`, diagnosis on the lamp).

## Notes

- Library behaviors taken from source reading (research R2–R4) stay **unverified** until
  T058–T062 run. Report them that way. The 15 s keepalive case of research R3 stays unverified
  after them too (owner decision 2026-12-21).
- If T062 shows the link dropping during normal update checks, change the keepalive in
  `include/ha_config.h` and research R3; the core and contracts stay.
- `remote_control_app/`, `feature_backlog/` and `HOME_ASSISTANT_MQTT_INTEGRATION.md` are the
  owner's untracked files: no task edits them.
