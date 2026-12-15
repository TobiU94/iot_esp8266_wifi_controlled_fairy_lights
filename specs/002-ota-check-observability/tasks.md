---
description: "Task list for feature 002: reliable, observable update checks"
---

# Tasks: Reliable, Observable Update Checks

**Input**: Design documents from `specs/002-ota-check-observability/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md),
[data-model.md](data-model.md), [contracts/](contracts/), [quickstart.md](quickstart.md)

**Tests**: Required. Constitution Principle VI: core logic is test-first. Each test task
is written before its implementation task, and must **fail for the intended reason**: a
wrong value, not a compile error. Where a test needs new types, the task before it
declares them without logic.

**Organization**: Tasks are grouped by user story. User Story 1 comes in two parts:
- Phase 3 covers the outcome and age of each check.
- Phase 6 adds the real time, because it is the most independent part and the lowest
  priority.

The phases follow the PR trajectory in [plan.md](plan.md#trajectory):

| PR | Phases |
|---|---|
| PR 1 | Foundational + US1 part A |
| PR 2 | US2 + US3 |
| PR 3 | US4 |
| PR 4 | US1 part B (real time) |

## Format: `[ID] [P?] [Story] Description`

- **[P]**: can run in parallel (different files, no dependency on an unfinished task).
- **[Story]**: the user story from spec.md (US1–US4).

## Conventions for every task

- **Test runs:** run `pio test -e native` after each task, or one suite with
  `-f test_<name>`. Trust the exit status, and keep runs free of `GMOCK WARNING`
  (CLAUDE.md).
- **Code style:** Allman braces, 4-space indents, `#pragma once`, `I` prefix for
  interfaces, `_` prefix for members. Core code uses `std::string`, never Arduino types.
- **Line endings:** before editing a file that has CRLF line endings, convert it to LF.
  Stage only the intended files, and check with `git diff --ignore-cr-at-eol`.
- **Commits:** small Conventional Commits. A refactor (`refactor:`) never contains a
  behavior change (Principle V).
- **PRs:** they go to `develop`, with the evidence template from CONTRIBUTING.md. The
  owner merges; Claude never does.
- **Evidence sizes:** every evidence task records both the flash and the RAM figures
  that `pio run -e nodemcuv2-release` prints, and their change against T001
  (Principle VIII).

---

## Phase 1: Setup

**Purpose**: Know the starting point the PRs are measured against.

- [X] T001 Rebase `feature/002-ota-check-observability` onto the current `develop`. Then run `pio test -e native` and `pio run -e nodemcuv2-release`, and note for the PR 1 description: the number of tests (123 expected), the image size (493,975 bytes expected) and the RAM use, using the environments in `platformio.ini`.

---

## Phase 2: Foundational (blocks all stories; part of PR 1)

**Purpose**: Two refactors that the user stories build on, both without behavior change.

- [X] T002 Write tests that pin today's `/ota/status` body exactly, in the new `test/test_ota_status_json/test_ota_status_json.cpp`. They target `bool formatOtaStatusJson(const OtaStatus &status, char *buffer, std::size_t size)`, declared in the new `lib/OtaStatusJson/OtaStatusJson.h` with a stub that returns `false`. Cases:
  - a valid newer release,
  - invalid `version.txt`,
  - failed lookup (`available` `null`),
  - a failed install with its error,
  - a `current` version longer than 64 characters (returns `false`).

  Copy the expected strings from the current `jsonFormat` in `lib/LightWebServer/LightWebServer.cpp`.
- [X] T003 Move the JSON building (`jsonFormat`, `lastInstallResultName()`, the value buffers and the compile-time buffer size) from the `/ota/status` handler in `lib/LightWebServer/LightWebServer.cpp` into `lib/OtaStatusJson/OtaStatusJson.cpp`. Expose the buffer size as `OtaStatusJson::BUFFER_SIZE`. The handler keeps the 500 reply when formatting fails, and the 200/503 choice. No Arduino headers in `lib/OtaStatusJson/`. T002 passes and the release build succeeds. Commit as `refactor:`.
- [X] T004 Change `IVersionSource::fetchAvailableVersion()` to return `VersionFetch` in `lib/OtaUpdater/OtaDependencies.h`, as in [contracts/core-boundaries.md](contracts/core-boundaries.md#changed-iversionsource-research-r3). Then:
  - Update `MockVersionSource`, `ReturnsVersion(version)` and a new `FetchFails(error = "")` helper in `test/mocks/MockOtaDependencies.h`.
  - Replace every `Return(false)` fetch in `test/test_ota_updater/test_ota_updater.cpp` with `FetchFails()`.
  - Adapt `OtaUpdater::fetchAvailableVersion()` in `lib/OtaUpdater/OtaUpdater.cpp`.

  All existing tests pass unchanged in meaning. Commit as `refactor:`.
- [X] T005 Make `Esp8266VersionSource` in `lib/Esp8266Ota/Esp8266VersionSource.h` and `.cpp` return `VersionFetch`, with `error` set as follows:
  - `HTTPClient::errorToString(code)` for a negative code,
  - `"HTTP <code>"` for any other non-200 code,
  - the `errorToString` text for a failed body read.

  Keep the serial messages. Check: `pio run -e nodemcuv2-release` succeeds. This adapter is unverified until the PR 1 on-device check.
- [X] T006 Bound and log the lookup in `lib/Esp8266Ota/Esp8266VersionSource.cpp` (plan Constraints "Blocking limit", research R11):
  - Add `OtaConfig::HTTP_TIMEOUT_MS = 5000` in `include/ota_config.h`, and call `http.setTimeout(OtaConfig::HTTP_TIMEOUT_MS)` before `GET()`. (Found in T021: it bounds the HTTP waits only; connect and TLS keep the library's 15 s. Owner accepted the corrected limit, research R11.)
  - Log `Fetching version.txt` at the start, and at the end `version.txt: ok after <n> ms` or `version.txt: failed (<reason>) after <n> ms`, measured with `millis()`. Quickstart steps 1 and 11 read these lines.
  - Check: `pio run -e nodemcuv2-release` succeeds.

**Checkpoint**: same behavior, the formatter is natively testable, fetch failures carry a reason, and a lookup has an explicit timeout and a logged duration.

---

## Phase 3: User Story 1, part A: the outcome and age of the last check (P1) 🎯 MVP, PR 1

**Goal**: `/ota/status` reports:
- how the last check ended,
- why it couldn't reach the server,
- how many checks in a row failed,
- how many seconds ago the check and the last install attempt happened.

**Independent Test**:
1. Make `version.txt` unreachable, trigger `/ota/check-now`, then query `/ota/status`. Expected: `lastCheck.result` `fetchFailed` with a reason, `consecutiveFailures` 1, and a small `agoSeconds`.
2. Restore access and trigger again. Expected: `upToDate` or `updateFound`, and 0 failures.

### Types (no logic yet)

- [X] T007 [US1] Declare `CheckResult` (`None`, `FetchFailed`, `InvalidVersion`, `UpToDate`, `UpdateFound`) and a `LastCheck` status struct (result, error, consecutiveFailures, age) in `lib/OtaUpdater/OtaUpdater.h`. Give the install status an age too. Each age is "none" or whole seconds (`bool hasEvent; uint64_t agoSeconds`). Add `OtaStatus::lastCheck`, but don't fill anything in yet. Field rules: `data-model.md` CheckRecord.result, CheckRecord.error, CheckRecord.consecutiveFailures. Add `PrintTo(CheckResult)` in `test/test_ota_updater/test_ota_updater.cpp`.

### Tests (write first; they must fail)

- [X] T008 [US1] Tests in `test/test_ota_updater/test_ota_updater.cpp` that the outcome of each check is mapped to `lastCheck.result` (`data-model.md` CheckRecord.result). Parameterized over manual (`checkForUpdateNow()`) and automatic (`checkForUpdateIfDue()`) checks. Cases:
  - `None` before any check,
  - fetch failed → `FetchFailed`,
  - invalid version → `InvalidVersion`,
  - not newer → `UpToDate`,
  - newer, install fails → `UpdateFound`, with `lastInstall` `Failed`,
  - newer, install `NoUpdate` → `UpdateFound`.

  These are spec US1 scenarios 1, 3, 4 and 5.
- [X] T009 [US1] Tests that a `FetchFailed` stores the fetch error cut to 64 characters and sanitized like install errors, that the error is empty for every other outcome, and that a later successful check clears it (`data-model.md` CheckRecord.error). Reuse the cases of `ErrorTextTest`. File: `test/test_ota_updater/test_ota_updater.cpp`.
- [X] T010 [US1] Tests for `consecutiveFailures` (`data-model.md` CheckRecord.consecutiveFailures):
  - it is 0 at start,
  - each `FetchFailed` adds 1, manual or automatic,
  - any other outcome resets it to 0, including `InvalidVersion`.

  File: `test/test_ota_updater/test_ota_updater.cpp`.
- [X] T011 [US1] Test that 20 `getUpdateStatus()` calls, with the live lookup failing and with it succeeding, leave `lastCheck` (result, error, count) unchanged and never install (FR-005, SC-006). File: `test/test_ota_updater/test_ota_updater.cpp`.
- [X] T012 [US1] Tests for ages (`data-model.md` CheckRecord.atMs, InstallRecord.atMs, TimeReference). File: `test/test_ota_updater/test_ota_updater.cpp`. Cases:
  - "none" without an event;
  - a check at t queried at t + 95.9 s gives 95;
  - check and install each carry their own age;
  - an age is correct across a `millis()` wrap;
  - an install whose age exceeds 2^32 ms is reported correctly. Advance the `FakeClock` in steps under 2^32 ms, with a `checkForUpdateIfDue()` call (fetch fails) at each step.

### Implementation

- [X] T013 [US1] Add the 64-bit uptime to `lib/OtaUpdater/OtaUpdater.h` and `.cpp`:
  - private `_uptimeMs`, `_lastSeenMs` and `refreshUptime()`, which adds the wrap-safe `uint32_t(now − _lastSeenMs)` delta;
  - `refreshUptime()` is called first in `checkForUpdateIfDue()`, `checkForUpdateNow()` and `getUpdateStatus()`.

  Rules: `data-model.md` "Event times".
- [X] T014 [US1] Refactor: rename `sanitizeError()` in `lib/OtaUpdater/OtaUpdater.cpp` to a general `sanitizeText()`, and move its 64-character limit to one shared constant that `LastInstall::MAX_ERROR_LENGTH` refers to. No behavior change; existing tests pass. Commit as `refactor:` (Principle V).
- [X] T015 [US1] Record the check in `OtaUpdater::checkForUpdate()` in `lib/OtaUpdater/OtaUpdater.cpp`: result, sanitized error, failure count and `atMs` from the uptime (`data-model.md` CheckRecord.result, CheckRecord.error, CheckRecord.consecutiveFailures, CheckRecord.atMs). Also store `atMs` for install attempts (`data-model.md` InstallRecord.atMs). Both records use `sanitizeText()` from T014.
- [X] T016 [US1] Fill `OtaStatus::lastCheck` and both ages in `OtaUpdater::getUpdateStatus()` in `lib/OtaUpdater/OtaUpdater.cpp` from the stored records, before the live lookup, without changing them. T008–T012 pass.

### Status reply

- [X] T017 [US1] Tests in `test/test_ota_status_json/test_ota_status_json.cpp` for:
  - the `lastCheck` object per [contracts/ota-status.md](contracts/ota-status.md): every result name, `error` `null` unless `fetchFailed`, `consecutiveFailures`, `agoSeconds` `null` or a number, and `at` always `null`;
  - `lastInstall.agoSeconds` and `lastInstall.at` (`null`);
  - every `v0.4.0` field still present with the same values (T002 cases extended);
  - the largest possible reply fitting `OtaStatusJson::BUFFER_SIZE`: 64-character current version and errors, maximum `uint32_t` and `uint64_t` values.
- [X] T018 [US1] Extend `lib/OtaStatusJson/OtaStatusJson.cpp` to produce the T017 body and recompute `BUFFER_SIZE` from the format and the field maximums. In `lib/LightWebServer/LightWebServer.cpp`, make the reply buffer `static`. T017 passes.
- [X] T019 [P] [US1] Document `lastCheck` and `agoSeconds` in the `/ota/status` section of `README.md`: meanings, `null` cases, and that status queries don't count as checks.

### Evidence and PR 1

- [X] T020 [US1] Run `pio test -e native`, `pio run -e nodemcuv2-release` and `actionlint`. Note the test count, and the flash and RAM change against T001 (Principles III, VIII).
- [X] T021 [US1] Debug build with a temporary `firmware-missing.bin` URL in `include/ota_config.h`, then [quickstart.md](quickstart.md) §2 steps 1, 2, 4 and 11.
  - In this PR the first automatic check still comes one interval after start, so trigger the checks with `/ota/check-now`.
  - Restore `include/ota_config.h` byte for byte; `git diff --ignore-cr-at-eol` must be empty.
  - This verifies the T005 and T006 adapter changes: the reason is visible in the status, and the three lookup durations of step 11 are recorded.
  - If a measured duration exceeds the limit in plan.md, stop and report it before opening the PR: the plan's limit is then wrong.
- [X] T022 [US1] Push `feature/002-ota-check-observability` with an explicit refspec and open PR 1 into `develop`. Include the spec documents, and record the evidence and what was not run. (Done: PR #64; an OTA install of v0.4.0 through the new check code was run after all.)

**Checkpoint**: US1 part A works on its own. MVP: the owner can see whether checks are healthy.

---

## Phase 4: User Story 2: a lamp that is only on briefly still updates (P1), PR 2

**Goal**: The first automatic check runs at the first `tick()` after `setup()`, which is right after Wi-Fi is up. After that, checks follow the regular interval.

**Independent Test**: Reset the lamp and note when Wi-Fi comes up in the serial log. The first check must follow within 10 s, without any manual trigger.

- [X] T023 [US2] After PR 1 is merged, create `feature/002-ota-check-schedule` from the current `develop` (CLAUDE.md branching rules).
- [X] T024 [US2] Rename `checkForUpdateIfDue()` to `tick()` in `lib/OtaUpdater/OtaUpdater.h` and `.cpp`, `src/main.cpp` and `test/test_ota_updater/test_ota_updater.cpp`. Make `checkForUpdate()` private, and let the tests that called it use `checkForUpdateNow()`, which does the same today. No behavior change. Commit as `refactor:`.
- [X] T025 [US2] Tests in `test/test_ota_updater/test_ota_updater.cpp` for the first check (`data-model.md` Schedule.firstCheckDone):
  - the first `tick()` after construction checks at once, with the clock at 0, at an arbitrary value, or just before a wrap;
  - a second `tick()` right after it doesn't check;
  - a manual check before the first `tick()` doesn't prevent the immediate first automatic check.
- [X] T026 [US2] Tests for the regular interval after a check that reached the server (`data-model.md` Schedule.lastAutoCheckMs, Schedule.waitMs; FR-012, FR-014). File: `test/test_ota_updater/test_ota_updater.cpp`.
  - Outcomes covered: `UpToDate`, `InvalidVersion`, `UpdateFound` with a failed install.
  - The next automatic check is due when the elapsed time is ≥ the interval since the last automatic check started; that check is the reference.
  - Update the existing `PeriodicCheckDueTest` and `ElapsedSinceLastCheckTest` boundaries from `>` to `>=` (data-model due rule), and keep the rollover and "manual check doesn't move the timer" tests.
- [X] T027 [US2] Implement the schedule in `lib/OtaUpdater/OtaUpdater.h` and `.cpp`:
  - replace `_lastCheckMs` with `_firstCheckDone`, `_lastAutoCheckMs` and `_waitMs`;
  - due rule `!firstCheckDone || now − lastAutoCheckMs >= waitMs`, in wrap-safe `uint32_t`;
  - `waitMs` is set to the interval when an automatic check completes.

  - When nothing is due and nothing is waiting, `tick()` returns without heap allocation (no `std::string` built; Principle VIII).

  Fields: `data-model.md` Schedule.firstCheckDone, Schedule.lastAutoCheckMs, Schedule.waitMs. T025 and T026 pass.

**Checkpoint**: every start checks at once; with US1, the status shows the result.

---

## Phase 5: User Story 3: a failed check is retried soon (P2), PR 2

**Goal**: After a check that couldn't reach the server, the lamp retries after 1, 2, 4 … minutes, capped at the regular interval. The status reports `nextCheckInSeconds`.

**Independent Test**: Block the update server and let an automatic check fail. Expected: `nextCheckInSeconds` is about 60, then about 120 after the next failure. Unblock: the next retry succeeds, and `nextCheckInSeconds` returns to the regular interval.

- [X] T028 [P] [US3] Add an optional `OTA_RETRY_BASE_MS` (default 60000) and `OtaConfig::RETRY_BASE_MS` in `include/ota_config.h`.
  - An empty value from an unset environment variable must fall back to the default: `#if !defined(OTA_RETRY_BASE_MS) || (OTA_RETRY_BASE_MS + 0) == 0`.
  - In `platformio.ini`, pass `-D OTA_RETRY_BASE_MS=${sysenv.OTA_RETRY_BASE_MS}` in `nodemcuv2-debug` only.
  - Check that the debug build succeeds both with and without the variable set.
- [X] T029 [US3] Add a `retryBaseMs` constructor parameter to `OtaUpdater` in `lib/OtaUpdater/OtaUpdater.h` and `.cpp`, stored but not used yet. Pass `OtaConfig::RETRY_BASE_MS` from `src/main.cpp`, and 60000 from the test fixtures in `test/test_ota_updater/test_ota_updater.cpp`.
- [X] T030 [US3] Backoff tests in `test/test_ota_updater/test_ota_updater.cpp` (`data-model.md` Schedule.waitMs; FR-013, FR-017, SC-005):
  - With a 24 h interval and a 60 s base, consecutive automatic failures wait 1, 2, 4 … 1024 min, then 24 h from the 12th failure on.
  - With a 5 min interval and a 10 s base, the cap is reached earlier.
  - After 40 or more failures there is no shift overflow, and the wait stays capped.
  - A successful retry returns to the interval.
  - A manual failure during a retry period increments the count without moving the next automatic check. The automatic wait after it uses the count at that moment (research R9).
  - No gap ever exceeds the interval.
  - SC-004: for outages that start at an automatic check and end at any minute up to 59, the first automatic check after the end comes no later than 35 minutes after it (24 h interval, 60 s base).
- [X] T031 [US3] Tests for `OtaStatus::nextCheckInSeconds` in `test/test_ota_updater/test_ota_updater.cpp` (`data-model.md` Schedule.waitMs, derived `nextCheckInMs`; FR-016):
  - 0 before the first check;
  - `(waitMs − elapsed) / 1000` after a check;
  - 0 when overdue;
  - correct across a wrap;
  - unchanged by status queries.
- [X] T032 [US3] Implement the backoff and `nextCheckInSeconds` in `lib/OtaUpdater/OtaUpdater.h` and `.cpp` (`data-model.md` Schedule.waitMs, Schedule.nextCheckInMs (derived)):
  - After an automatic `FetchFailed`: `waitMs = min(retryBase << (n−1), interval)`, computed without overflow. Stop doubling once the value reaches the interval, or once n − 1 ≥ 32.
  - Otherwise: `waitMs = interval`.

  T030 and T031 pass.
- [X] T033 [US3] Test, then implement, `nextCheckInSeconds` in the status body: `test/test_ota_status_json/test_ota_status_json.cpp`, `lib/OtaStatusJson/OtaStatusJson.cpp`. Update the largest-reply test and `BUFFER_SIZE`. Contract: [contracts/ota-status.md](contracts/ota-status.md).
- [X] T034 [P] [US3] Update the documentation:
  - `README.md`: the schedule (first check at start, retries, 24 h cap) and `nextCheckInSeconds`.
  - `CLAUDE.md`: the optional `OTA_RETRY_BASE_MS` in the debug command line.

### Evidence and PR 2 (US2 + US3)

- [X] T035 [US3] Run `pio test -e native`, `pio run -e nodemcuv2-release` and `actionlint`, and note the flash and RAM change.
- [X] T036 [US3] On-device check with `OTA_CHECK_INTERVAL_MS=300000 OTA_RETRY_BASE_MS=10000` and the temporary `firmware-missing.bin` URL: [quickstart.md](quickstart.md) §2 steps 1, 2, 4 and 5. Step 1 must pass in 10 of 10 starts, at least 3 of them real power cycles (SC-001). Restore `include/ota_config.h` byte for byte.
- [X] T037 [US3] Full OTA path, [quickstart.md](quickstart.md) §3: with the real `FIRMWARE_URL`, the debug build installs the latest GitHub release through the new first check. This verifies the T005, T006, T027 and T032 path. Record how long the install blocked.
- [X] T038 [US3] Push `feature/002-ota-check-schedule` with an explicit refspec and open PR 2 into `develop` with the evidence, including the OTA update from T037.

**Checkpoint**: lamps that are only on briefly get updates, and short outages cost minutes, not days.

---

## Phase 6: User Story 4: an update doesn't switch off lights that are on (P2), PR 3

**Goal**: An automatic check that finds a release while the lights are on postpones the install. The lamp installs when the lights are switched off, or at the next automatic check anyway. A manual check installs at once.

**Independent Test**:
1. With the lights on, let an automatic check find a release. Expected: `waitingUpdate` is set and the relay stays on.
2. Switch the lights off with `/off`. Expected: the install starts within 10 s.
3. Repeat, leaving the lights on. Expected: the next automatic check installs anyway.

- [X] T039 [US4] After PR 2 is merged, create `feature/002-lights-aware-install` from the current `develop`.
- [X] T040 [P] [US4] Add `ILightState` in the new header `lib/Hal/ILightState.h` per [contracts/core-boundaries.md](contracts/core-boundaries.md#new-ilightstate-research-r6) (research R6). Add `FakeLightState` (a public `bool on = false`, like `FakeClock`) to `test/mocks/MockOtaDependencies.h`.
- [X] T041 [P] [US4] Tests in `test/test_relay_controller/test_relay_controller.cpp` that `RelayController` used as an `ILightState &` reports `lightsOn()`: `false` after `begin()`, `true` after `turnOn()`, `false` after `turnOff()`.
- [X] T042 [US4] Make `RelayController` implement `ILightState` (include `ILightState.h`) in `lib/RelayController/RelayController.h` and `.cpp`: `lightsOn()` returns the commanded state, the same as `isOn()` (Principle II). T041 passes.
- [X] T043 [US4] Add an `ILightState &` constructor parameter to `OtaUpdater` in `lib/OtaUpdater/OtaUpdater.h` and `.cpp` (include `ILightState.h`), stored but not used yet. Check that both `pio test -e native` and the release build resolve the header from `lib/Hal/`.
  - Test fixtures in `test/test_ota_updater/test_ota_updater.cpp` pass a `FakeLightState` that is off, so existing behavior is unchanged.
  - In `src/main.cpp`, construct `relay` before `otaUpdater` and inject it.
- [X] T044 [US4] Tests in `test/test_ota_updater/test_ota_updater.cpp` (`data-model.md` WaitingUpdate.waiting, WaitingUpdate.version; FR-021, FR-025):
  - with the lights off, an automatic `UpdateFound` installs at once;
  - with the lights on, it doesn't install and records the waiting version;
  - the check is still reported as `UpdateFound`.
- [X] T045 [US4] Tests that while an update waits (FR-022):
  - a `tick()` with the lights still on does nothing (no fetch, no install);
  - the first `tick()` after the lights go off installs without fetching again, clears the waiting update and records the install;
  - the schedule is unchanged by that install.

  File: `test/test_ota_updater/test_ota_updater.cpp`.
- [X] T046 [US4] Tests for the next automatic check while an update waits (FR-023, `data-model.md` WaitingUpdate.waiting):
  - `UpdateFound` with the lights on installs anyway;
  - `UpToDate` or `InvalidVersion` clears the waiting update without installing;
  - `FetchFailed` keeps it;
  - after a postponing check, the next wait is the interval.

  File: `test/test_ota_updater/test_ota_updater.cpp`.
- [X] T047 [US4] Tests for manual checks while an update waits (FR-025, FR-015, `data-model.md` WaitingUpdate.waiting):
  - a manual check that finds an update installs at once with the lights on, and clears the waiting update;
  - a manual check that finds `UpToDate` or `InvalidVersion` clears the waiting update without installing;
  - neither moves the automatic schedule.

  File: `test/test_ota_updater/test_ota_updater.cpp`.
- [X] T048 [US4] Implement the waiting update in `lib/OtaUpdater/OtaUpdater.h` and `.cpp` per the `data-model.md` state transitions. Fields: `data-model.md` WaitingUpdate.waiting, WaitingUpdate.version.
  - The decision to postpone applies only to automatic checks.
  - `tick()` installs a waiting update once `lightsOn()` is false.
  - Add `OtaStatus::waitingUpdate` (waiting flag and version).
  - `tick()` stays free of heap allocation while an update waits and the lights are on.

  T044–T047 pass.
- [X] T049 [US4] Test, then implement, `waitingUpdate` (`{"version": "…"}` or `null`) in the status body: `test/test_ota_status_json/test_ota_status_json.cpp`, `lib/OtaStatusJson/OtaStatusJson.cpp`. Update the largest-reply test and `BUFFER_SIZE`.
- [X] T050 [P] [US4] Update `README.md`:
  - installs postponed while the lights are on, and the fallback at the next check;
  - `waitingUpdate`;
  - as a known limitation: `/off` can now start a waiting install, and the lights are off after any update restart.
- [X] T051 [US4] Run `pio test -e native`, `pio run -e nodemcuv2-release` and `actionlint`, and note the flash and RAM change.
- [X] T052 [US4] On-device check, [quickstart.md](quickstart.md) §2 steps 6–9, with short timings and the missing-firmware URL. Then the full OTA path, §3, with the real URL. Restore `include/ota_config.h`.
- [X] T053 [US4] Push `feature/002-lights-aware-install` with an explicit refspec and open PR 3 into `develop` with the evidence.

**Checkpoint**: automatic updates no longer switch off lights that are in use.

---

## Phase 7: User Story 1, part B: real UTC time of events (P1, lowest risk), PR 4

**Goal**: Once the lamp has a plausible real time, `lastCheck.at` and `lastInstall.at` show the UTC time of the event. That includes events from before the time was known.

**Independent Test**: Reset the lamp and wait about a minute. Expected: both `at` fields show a plausible UTC time. With NTP blocked, they are `null`, and everything else works as fast as before.

- [X] T054 [US1] After PR 3 is merged, create `feature/002-real-time` from the current `develop`.
- [X] T055 [P] [US1] Add `IWallClock` to `lib/OtaUpdater/OtaDependencies.h` per [contracts/core-boundaries.md](contracts/core-boundaries.md#new-iwallclock-research-r4-r5). Add `FakeWallClock` (public `bool known = false; int64_t epochSeconds = 0;`) to `test/mocks/MockOtaDependencies.h`.
- [X] T056 [P] [US1] Tests in the new `test/test_utc_time/test_utc_time.cpp` for pure functions declared in the new `lib/OtaUpdater/UtcTime.h`, with stubs.
  - `formatUtcIso(int64_t epochSeconds, char (&out)[21])`:
    - 0 → `1970-01-01T00:00:00Z`;
    - 1797120000 → `2026-12-13T00:00:00Z`;
    - a leap day (2028-02-29);
    - 31 December to 1 January;
    - 2100-03-01, a year that is not a leap year.
  - `parseBuildTimestamp(const char *, int64_t &)`:
    - `2026-12-13T01:29:21` parses;
    - `19700101-101010`, `Dec 13 2026 10:00:00`, the empty string, and out-of-range fields don't.
  - `plausibilityFloor(const char *buildTimestamp)`: the parsed build time, else 1797120000.
- [X] T057 [US1] Implement `lib/OtaUpdater/UtcTime.cpp` with days-from-civil arithmetic, without `gmtime()` (research R4, R5). T056 passes.
- [X] T058 [US1] Tests in `test/test_ota_updater/test_ota_updater.cpp` (`data-model.md` TimeReference; FR-008, FR-010):
  - the UTC time is unknown while `FakeWallClock` isn't `known`, or is below the floor;
  - once known, the event time = `utcNow − agoSeconds`, for both records, including events that happened before the time became known;
  - no time for records without an event.
- [X] T059 [US1] Add `IWallClock &` to the `OtaUpdater` constructor in `lib/OtaUpdater/OtaUpdater.h` and `.cpp` (`data-model.md` TimeReference.atUtc (derived)):
  - the floor comes from `BuildInfo::buildTimestamp` via `plausibilityFloor()`;
  - the status carries an optional event epoch per record;
  - update the fixtures in `test/test_ota_updater/test_ota_updater.cpp`.

  T058 passes.
- [X] T060 [US1] Test, then implement, the `at` strings, or `null`, for `lastCheck` and `lastInstall` in the status body: `test/test_ota_status_json/test_ota_status_json.cpp`, `lib/OtaStatusJson/OtaStatusJson.cpp`. Update the largest-reply test and `BUFFER_SIZE`.
- [X] T061 [US1] Create the adapter `Esp8266WallClock` in the new `lib/Esp8266Ota/Esp8266WallClock.h` and `.cpp`:
  - `begin()` calls `configTime(0, 0, "pool.ntp.org", "time.google.com")`;
  - `utcNow()` reads `time(nullptr)` and returns `false` while it is 0;
  - neither blocks.

  In `src/main.cpp`, call `begin()` after `autoConnect()` and inject the adapter into `OtaUpdater`. It is unverified until T065.
- [X] T062 [P] [US1] Document in `README.md` the `at` fields and the outbound NTP connection (UDP 123 to `pool.ntp.org` and `time.google.com`, or the router's NTP server from DHCP) (Principle IV).
- [X] T063 [P] [US1] Update the architecture table in `CLAUDE.md`: contracts `IWallClock`, `ILightState` (`lib/Hal/`) and the changed `IVersionSource`; core modules `OtaStatusJson` and `UtcTime`; adapter `Esp8266WallClock` (Principle IX, single source of truth).
- [X] T064 [US1] Run `pio test -e native`, `pio run -e nodemcuv2-release` and `actionlint`, and note the flash and RAM change. (Done 2026-12-14: 226/226 native tests, release build and actionlint pass, no project warnings. Against `develop` 69e1b7e: flash +2,134 B (496,867 → 499,001, 47.8 %), RAM +280 B (34,412 → 34,692, 42.3 %), `firmware.bin` +2,128 B (501,024 → 503,152).)
- [X] T065 [US1] On-device check, [quickstart.md](quickstart.md) §2 steps 3 and 10. For step 10, block NTP at the router, or start the lamp with the internet down, and time `/on` and `/off` both ways (≤ 1 s, SC-007). Then the full OTA path, §3, because `setup()` changed (Principle III). Restore `include/ota_config.h`. (Done 2026-12-15 on a0c276e, evidence in PR 4: steps 3, 4, 5 pass; §3 installed v0.4.0, blocking about 26.5 s; `include/ota_config.h` restored. Step 10: `at` `null` while blocked and checks on schedule. Slow replies were equally rare with and without NTP and on `develop` (1.1–1.5 % over 1 s, up to 3 s, Wi-Fi path), so SC-007's "as with the time service reachable" holds, but not the strict 1 s for every request.)
- [X] T066 [US1] Push `feature/002-real-time` with an explicit refspec and open PR 4 into `develop` with the evidence. (Done 2026-12-15: PR #67, merged.)

**Checkpoint**: all four stories are done on `develop`.

---

## Phase 8: Release and close

- [X] T067 Run the complete on-device check, [quickstart.md](quickstart.md) §2 steps 1–10 and §3, on a build of the current `develop`. Note in the evidence any SC-001 to SC-008 criterion that wasn't measured. (Done 2026-12-15 on `develop` 1ec8c72, §2 steps 1–11 and §3, evidence in PR #68. All pass except SC-007: `at` and the schedule pass, but 1–2 % of `/on`/`/off` requests take over 1 s (once 7.7 s) on this Wi-Fi, as on `develop` before PR 4; measured, not passed. SC-001 timed on 15 resets only; of 3 real power cycles, 2 show a check at start, 1 left no record. Not measured: NTP blocked alone, a DNS server that doesn't answer.)
- [X] T068 Open the release PR `develop` → `main` with `#minor` in its title. Record the on-device check from T067 (Safety and Release Constraints). The owner merges with "Create a merge commit". (Done 2026-12-15: PR #68, merged as bd0b0ca; release run 49647371547 published `v0.5.0`, all release checks `OK`.)
- [X] T069 Watch the lamp after its update. `/build/info` must show the new version. `/ota/status` must show `lastCheck.result` `upToDate`, `consecutiveFailures` 0, `nextCheckInSeconds` about 86400, and a plausible `at`. (Done 2026-12-15: started with `POST /ota/check-now`, since `v0.4.0` checks only every 24 h. `/build/info` `0.5.0`, `bd0b0ca`, built 2026-12-15T21:06:42; `/ota/status` `upToDate`, `consecutiveFailures` 0, `nextCheckInSeconds` 86363 at 33 s after the check, `at` `2026-12-15T21:11:04Z`.)
- [X] T070 Open the back-merge PR `main` → `develop`, and record the T069 result in its description. (Done 2026-12-15: back-merge PR from `feature/sync-main-into-develop-v0.5.0`.)

---

## Dependencies and execution order

```text
T001 → Phase 2 (T002→T003; T004→T005→T006) → Phase 3 US1-A → [PR 1]
     → Phase 4 US2 (T024 first) → Phase 5 US3 → [PR 2]
     → Phase 6 US4 → [PR 3]
     → Phase 7 US1-B → [PR 4]
     → Phase 8 release
```

- **Phase 2** blocks everything: every later task builds on the formatter (T003) and on `VersionFetch` (T004).
- **US2** needs PR 1 only for the evidence: its result shows in the status. Its code needs only Phase 2.
- **US3** needs US2's schedule (T027).
- **US4** needs `tick()` (T024) and the schedule (T027).
- **US1 part B** needs only Phase 3. It can move before PR 2 or PR 3 if the owner prefers.
- **Within each phase:** types first, then tests that fail, then the implementation, then the status body, then docs and evidence.

## Parallel opportunities

The tests and core code share `test/test_ota_updater/test_ota_updater.cpp` and
`lib/OtaUpdater/OtaUpdater.cpp`, so most tasks run in order. Tasks marked [P] touch
other files:

- **Phase 3:** T019 (README) in parallel with T013–T018.
- **Phase 5:** T028 (config) and T034 (docs) in parallel with the core tasks.
- **Phase 6:** T040 (contract and fake) and T041 (relay test) together; T050 (README) at any point.
- **Phase 7:** T055 (contract) and T056 (time tests) together; T062 (README) and T063 (CLAUDE.md) at any point.

## Implementation strategy

- **MVP:** Phases 1–3 (PR 1). With it, the owner can see whether update checks are healthy. It changes nothing about when checks or installs happen, so it carries the lowest risk.
- **Main value:** PR 2 (US2 and US3). Lamps that are only on briefly get updates, and outages cost minutes, not days. An early release is possible here (plan: "Optional earlier release").
- **Then** PR 3 (US4) and PR 4 (real time), then one release.

## Notes

- `data-model.md` is the source for field limits and rules. Tasks cite it instead of
  repeating the rules.
- Every on-device step that changes `include/ota_config.h` ends by restoring it byte for
  byte. Never commit the temporary URL.
- A passing build is not working hardware, and a USB flash is not an OTA update.
  Label the evidence accordingly.
