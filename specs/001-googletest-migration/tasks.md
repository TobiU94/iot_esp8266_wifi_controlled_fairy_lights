---
description: "Task list for the GoogleTest/GoogleMock migration of the native test suite"
---

# Tasks: Host Test Suite on GoogleTest and GoogleMock

**Input**: Design documents from `specs/001-googletest-migration/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/](contracts/), [quickstart.md](quickstart.md)

**Tests**: This feature *is* the test suite. The tests describe behavior that
already exists, so they can't fail before the code is written. The recorded
test-first exception (spec FR-016, plan Constitution Check VI) replaces that
with the **mutation matrix** in data-model.md: every migrated test and every
new row must fail under at least one deliberate, temporary defect. Defects
are never committed.

**Organization**: Two pull requests (spec FR-015). PR 1 covers Phases 1–5
(US1 and US2). PR 2 covers Phases 6–7 (US3) and starts only after PR 1 is
merged.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel (different files, no dependencies on incomplete tasks)
- **[Story]**: The user story from spec.md (US1, US2, US3)

## Ground rules for every task

- **Line endings.** Files under `lib/`, `src/`, `test/` and `include/` show
  CRLF-only changes in the working tree. Write rewritten test files with LF
  endings. Stage only the files a task names, and check the staged diff with
  `git diff --cached --ignore-cr-at-eol` and `git diff --cached | grep -c $'\r'`
  (the count must be 0).
- **Do not touch** `lib/`, `src/`, `include/`, the firmware environments in
  `platformio.ini`, `.github/workflows/ci.yml`, untracked owner folders, the
  `TODO` file or `git stash` entries.
- **Mutations** (temporary defects in `lib/`) follow quickstart.md V5 exactly:
  back the file up to `.pio/mutation/`, apply the defect, run the suite, copy
  the file back, and check with `cmp` that it is byte-identical. Never use
  `git checkout` or `git stash` to undo a mutation. Before every commit,
  `git diff --ignore-cr-at-eol -- lib/` must be empty.
- **Code style**: Allman braces, 4-space indents, `#pragma once`, interfaces
  prefixed with `I` and members prefixed with `_`, Conventional Commits ending
  with the `Co-Authored-By` trailer.
- **Evidence**: every result goes into
  `specs/001-googletest-migration/evidence.md`, labeled as native test,
  firmware build, board upload or on-device check (Principle VII).

---

## Phase 1: Setup (PR 1)

**Purpose**: Branch, design documents and recorded baselines.

- [X] T001 Update `develop` and create the feature branch: `git fetch origin && git switch develop && git pull --ff-only origin develop && git switch -c feature/001-googletest-migration`. Before switching, confirm with `git status --short` that the only changes are the CRLF noise, the untracked owner files and `specs/001-googletest-migration/`; they carry over untouched.
- [X] T002 Create `specs/001-googletest-migration/evidence.md` with the sections "Baseline", "PR 1" and "PR 2". Under each, add the subsections "Native tests", "Mutation matrix", "Firmware build", "Board upload: not run", "On-device: not run" and "OTA: not run". Give the reason for the last three: no firmware change (spec FR-012).
- [X] T003 Record the baselines in `specs/001-googletest-migration/evidence.md`:
  - Native test: `pio test -e native`. Expected: 17 test cases, 17 succeeded. Record PlatformIO's duration.
  - Firmware build: the section sizes from quickstart.md V10. Expected: equal to the table in research.md R8. If they differ, record the new values and use them as the baseline for T022.
- [X] T004 Commit the design documents: `git add specs/001-googletest-migration/`, then `git commit -m "docs: add spec, plan and tasks for GoogleTest migration (001)"`. Do not add `.specify/feature.json`; it is gitignored.

**Checkpoint**: The branch exists and the baselines are recorded.

---

## Phase 2: Foundational (blocking: harness and test doubles)

**Purpose**: The GoogleTest build, the shared `main()` and the four test
doubles. Every user story needs them.

**⚠️ CRITICAL**: The suite is red from T005 until T012, because the Unity
tests stop compiling once the framework changes. Phases 2 and 3 therefore
land in **one** commit (T015, as the owner decided), so every commit on the
branch is green.

- [ ] T005 Edit only `[env:native]` in `platformio.ini`. Add `test_framework = googletest` and `lib_deps = google/googletest@1.17.0`, and add `-std=gnu++17` to `build_flags`. Above that flag, add a comment saying it must match the firmware standard (`gnu++17` from framework-arduinoespressif8266, GCC 10.3; research.md R1–R3). Keep `platform = native`, `lib_compat_mode = strict`, `-I include` and `-D NATIVE_TEST_BUILD` as they are. Leave the `nodemcuv2-*` sections byte-identical.
- [ ] T006 Create `test/gtest_main.cpp` as specified in contracts/test-harness.md "Files" and research.md R4:
  - `static_assert(__cplusplus == 201703L, "...must match firmware gnu++17...")`
  - `main(int argc, char **argv)` calls `::testing::InitGoogleMock(&argc, argv)` and stores `const int result = RUN_ALL_TESTS();`
  - *After* the run, if `::testing::UnitTest::GetInstance()->test_to_run_count() == 0`, print `ERROR: no tests ran` to `stderr` and return `1`; otherwise return `result`.

  Add a header comment explaining why the check must come after the run (the filter is applied inside `RUN_ALL_TESTS`).
- [ ] T007 Prove the empty-run guard by making it fail first. Create a temporary folder `test/test_harness_guard/` containing one `.cpp` file with only `#include <gtest/gtest.h>`. Run `pio test -e native -f test_harness_guard; echo "exit=$?"`. Expected: the suite is `ERRORED`, the output says `ERROR: no tests ran`, and the exit code is non-zero. Then delete `test/test_harness_guard/` and record the result in `specs/001-googletest-migration/evidence.md` (PR 1, native tests).
- [ ] T008 [P] Rewrite `test/mocks/MockHal.h` as a GoogleMock class according to contracts/test-doubles.md `MockHal`. It contains `#pragma once`, `#include <gmock/gmock.h>`, `#include "IHal.h"`, and `MOCK_METHOD` for `pinMode`, `digitalWrite` and `digitalRead`, each with `(override)`. Remove all counter and `last*` fields. Add a comment that tests use it as `::testing::StrictMock<MockHal>`.
- [ ] T009 [P] Rewrite `test/mocks/MockOtaDependencies.h` according to contracts/test-doubles.md:
  - `MockVersionSource`: `MOCK_METHOD(bool, fetchAvailableVersion, (std::string &), (override))`
  - `MockFirmwareInstaller`: `MOCK_METHOD(FirmwareUpdateResult, install, (const char *), (override))`
  - `FakeClock`, replacing `MockClock`: `uint32_t currentMs = 0;` and `uint32_t millis() const override`
  - `inline auto ReturnsVersion(const std::string &version)` returning `::testing::DoAll(::testing::SetArgReferee<0>(version), ::testing::Return(true))`

  Add comments on contract fidelity: a failure is `Return(false)` with the out-parameter untouched, and installers return only `FirmwareUpdateResult` values.

**Checkpoint**: The harness and the doubles are in place. Story work can start.

---

## Phase 3: User Story 1 - Existing tests run on the new framework with the same command (Priority: P1) 🎯 MVP

**Goal**: All 17 Unity tests are migrated one to one to GoogleTest, and Unity
is gone. `pio test -e native` passes.

**Independent Test**: quickstart.md V1, V2, V3, V4, V6, V7 and V8.

- [ ] T010 [P] [US1] Rewrite `test/test_relay_controller/test_relay_controller.cpp`. It must satisfy data-model.md `Test suite.Rule` (no Arduino or adapter headers) and `Fixture.Owns` / `Fixture.Rule` for `RelayControllerTest`, and follow data-model.md "Test-to-test mapping" rows R1–R3. Use `#include <gmock/gmock.h>`, `"RelayController.h"` and `"../mocks/MockHal.h"`, and a fixture that holds a `::testing::StrictMock<MockHal> hal` and a `RelayController relay{hal, 5}` (pin 5 = D1). Write the tests:
  - `BeginConfiguresPinAsOutputAndTurnsOff`: in an `InSequence`, expect `pinMode(5, IHal::PIN_OUTPUT)` and then `digitalWrite(5, IHal::PIN_LOW)`; call `begin()`; `EXPECT_FALSE(relay.isOn())`.
  - `TurnOnWritesHigh`: in an `InSequence`, expect `pinMode`, then `digitalWrite(5, LOW)`, then `digitalWrite(5, HIGH)`; call `begin()` and `turnOn()`; `EXPECT_TRUE(relay.isOn())`.
  - `TurnOffWritesLow`: the sequence `pinMode`, LOW, HIGH, LOW; call `begin()`, `turnOn()` and `turnOff()`; `EXPECT_FALSE(relay.isOn())`.

  The file has no `main()` and no `unity.h`. Keep the original explanatory comments where they still apply.
- [ ] T011 [US1] In `test/test_ota_updater/test_ota_updater.cpp`, replace the Unity includes, constants and fixture struct. It must satisfy data-model.md `Test suite.Rule`. Write a `class OtaUpdaterTest : public ::testing::Test` according to data-model.md `Fixture.Owns` and `Fixture.Rule` (`OtaUpdaterTest`): `BuildInfo{"1.2.3", "a1b2c3", "2026-01-01T12:00:00"}`, `StrictMock<MockVersionSource>`, `StrictMock<MockFirmwareInstaller>`, `FakeClock`, and an `OtaUpdater` with `FIRMWARE_URL` and `CHECK_INTERVAL_MS = 100`. Then migrate O0–O6 one to one, following data-model.md "Test-to-test mapping" (test names in the "PR 1 replacement" column):
  - Fetch success uses `EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("…"))`.
  - Fetch failure uses `.WillOnce(Return(false))`.
  - An install uses `EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL))).WillOnce(Return(FirmwareUpdateResult::Succeeded))`.
  - "0 installs" is expressed by setting no install expectation (StrictMock); add `.Times(0)` only where it makes the test clearer.
  - Status fields use `EXPECT_FALSE`/`EXPECT_TRUE`/`EXPECT_EQ("1.2.3", status.currentVersion)`/`EXPECT_TRUE(status.availableVersion.empty())`.
- [ ] T012 [US1] In `test/test_ota_updater/test_ota_updater.cpp`, migrate O7–O13 one to one, following data-model.md "Test-to-test mapping" and its "Mapping notes":
  - O7, O8: set `clock.currentMs` to 99 and to 100; expect no fetch.
  - O9, O10: 1 fetch with `ReturnsVersion("1.2.3")`.
  - O11: three consecutive `checkForUpdateIfDue()` calls, at `UINT32_MAX - 10u`, then `20`, then `100`. Before each step, set that step's `EXPECT_CALL`, and after it call `::testing::Mock::VerifyAndClearExpectations(&versionSource)`.
  - O12: keep the loop over `{Failed, NoUpdate, Succeeded}`, and build *local* `StrictMock` doubles, `FakeClock` and `OtaUpdater` inside each iteration.
  - O13: keep the original steps. At 201 ms, set `clock.currentMs = 201` and call `VerifyAndClearExpectations` without a new expectation or a call, exactly as data-model.md "Mapping notes" (O13) describes.

  Delete the Unity `main()` and the `RUN_TEST` list.
- [ ] T013 [US1] Run quickstart.md V1, V2 and V3, which log to `.pio/native.log`:
  - Expected: exit 0 and exactly 17 tests: GoogleTest's "ran" lines add up to 3 + 14, which must equal PlatformIO's "17 test cases".
  - Record PlatformIO's duration; it must be at most 30 s.
  - `grep -c "GMOCK WARNING" .pio/native.log` must print 0.
  - The header check from V2 must print nothing (data-model.md `Test suite.Rule`).
  - `git grep -nE "unity\.h|UNITY_BEGIN|RUN_TEST|TEST_ASSERT" -- test/` must print nothing.
  - `git grep -n "int main" -- test/` must print only `test/gtest_main.cpp`.

  If a StrictMock expectation fails against unchanged production code, stop and report it to the owner as a finding (plan.md "Risks"); do not loosen the test. Record the results in `specs/001-googletest-migration/evidence.md`, with the offline claim labeled as reasoning (spec SC-002).
- [ ] T014 [US1] Run quickstart.md V4, V6, V7 and V8, and record each command and its exit code in `specs/001-googletest-migration/evidence.md`:
  - V4: temporarily change `IHal::PIN_HIGH` to `IHal::PIN_LOW` in the `TurnOnWritesHigh` expectation in `test/test_relay_controller/test_relay_controller.cpp`. Expected: non-zero exit, and the output names the test and the expected and actual call. Then undo the edit. This is the local evidence for spec SC-007.
  - V6: `-a "--gtest_filter=DoesNotExist*"`. Expected: non-zero exit.
  - V7: `-a "--gtest_shuffle" -a "--gtest_repeat=10"`. Expected: exit 0 (data-model.md `Fixture.Rule`).
  - V8: a single test, `OtaUpdaterTest.ManualCheckDoesNotResetPeriodicCheckTimer`. Expected: exit 0 and 1 test.
- [ ] T015 [US1] Commit Phases 2 and 3 as one green commit. Stage exactly `platformio.ini`, `test/gtest_main.cpp`, `test/mocks/MockHal.h`, `test/mocks/MockOtaDependencies.h`, `test/test_relay_controller/test_relay_controller.cpp`, `test/test_ota_updater/test_ota_updater.cpp` and `specs/001-googletest-migration/evidence.md`. Apply the line-ending checks from the ground rules. Commit as `test: migrate native tests from Unity to GoogleTest/GoogleMock`; the body names the one-to-one mapping (data-model.md) and the empty-run guard.

**Checkpoint**: US1 is complete. The migrated suite is green under the same command.

---

## Phase 4: User Story 2 - Interactions with boundaries are checked with mock objects (Priority: P2)

**Goal**: Every migrated test is shown to fail under at least one deliberate
defect, and the mocks name the unexpected, missing or repeated call (spec
FR-016, SC-004, SC-008).

**Independent Test**: quickstart.md V5 over the PR 1 part of the mutation matrix.

- [ ] T016 [US2] Run the relay mutations M01–M05 from data-model.md "Mutation matrix" on `lib/RelayController/RelayController.cpp`, one at a time, following quickstart.md V5 with suite `test_relay_controller`. For each, record the failing tests in `specs/001-googletest-migration/evidence.md` and confirm that every test in "Must fail" is among them. After the last one, `cmp` must confirm the file is restored and `git diff --ignore-cr-at-eol -- lib/` must be empty.
- [ ] T017 [US2] Run the OTA mutations M10–M23 and M26 from data-model.md "Mutation matrix" on `lib/OtaUpdater/OtaUpdater.cpp` the same way, with suite `test_ota_updater`. For M14 and M26, check that the failure message names the call: "unexpected call" for `install("")`, "called more times than expected" for the second install. Record each result in `specs/001-googletest-migration/evidence.md`. If a "Must fail" test passes, stop and report it.
- [ ] T018 [US2] In `specs/001-googletest-migration/evidence.md`, add a coverage line for each of R1–R3 and O0–O13 naming the mutations that made it fail; each must have at least one. Review `test/mocks/MockHal.h` and `test/mocks/MockOtaDependencies.h` against contracts/test-doubles.md "Allowed behaviors" and "Removed": no fetch failure writes the out-parameter, no installer returns a value outside `FirmwareUpdateResult`, and `FakeClock::millis` is `override`. Confirm `git diff --ignore-cr-at-eol -- lib/` is empty, then commit the evidence as `docs: record mutation evidence for 001 PR 1`.

**Checkpoint**: US2 is complete. Every migrated test has been shown to fail under a deliberate defect.

---

## Phase 5: PR 1 polish and delivery

**Purpose**: Documentation (FR-014), firmware check (FR-012, SC-005), the pull
request.

- [ ] T019 [P] Update `CLAUDE.md`:
  - In "Commands", change "(Unity)" to "(GoogleTest/GoogleMock)" and add the single-suite, single-test (`-f … -a "--gtest_filter=…"`) and shuffle (`-a "--gtest_shuffle" -a "--gtest_repeat=10"`) commands from contracts/test-harness.md.
  - In the Architecture table's "Tests" row, change "Unity" to "GoogleTest/GoogleMock; shared `main()` in `test/gtest_main.cpp`; StrictMock doubles in `test/mocks/`".
  - In "Pitfalls", add one line: "the exit status is the gate; PlatformIO's case count can undercount after a `GMOCK WARNING`, so keep runs warning-free" (research.md R5).
- [ ] T020 [P] Update `CONTRIBUTING.md`. In section "5. Verify before opening a pull request", add how to run one suite or test, and state that tests use GoogleTest/GoogleMock with doubles in `test/mocks/` that must honor the contracts. Check `README.md` with `grep -n -i unity README.md`; change it only if it mentions Unity (it currently doesn't).
- [ ] T021 Commit the documentation: stage `CLAUDE.md` and `CONTRIBUTING.md`, and commit as `docs: describe GoogleTest native tests in CLAUDE.md and CONTRIBUTING.md`.
- [ ] T022 Run quickstart.md V10 and V11:
  - Every section size must equal the T003 baseline.
  - `git diff --ignore-cr-at-eol --stat develop -- lib/ src/ include/ .github/` must be empty.
  - `git diff --ignore-cr-at-eol develop -- platformio.ini` must show changes inside `[env:native]` only.
  - `actionlint` must pass.

  Record the results as firmware build evidence in `specs/001-googletest-migration/evidence.md` and commit it as `docs: record firmware build evidence for 001 PR 1`.
- [ ] T023 Prepare and open PR 1:
  1. `git fetch origin`. If `origin/develop` has new commits, `git merge origin/develop` and rerun `pio test -e native` (17/17).
  2. `git push -u origin feature/001-googletest-migration` and `gh pr create --base develop --title "test: migrate native tests to GoogleTest/GoogleMock"`.

  The body follows the CONTRIBUTING.md template:
  - "What and why": link to `specs/001-googletest-migration/`.
  - The test-to-test mapping (data-model.md, PR 1 column).
  - The mutation results (which defects made which tests fail).
  - "Evidence": native tests pass, 17/17, with the duration; V4 and V6–V8 results; firmware build: section sizes equal to the baseline; board upload not run; on-device not run; OTA not run. Explain why: no firmware change.
  - "Known limitations": research.md R5 (case-count undercount), R8 (binary not reproducible), and the R10 follow-up.

  End the body with the Claude Code attribution line. Wait for `test-and-build` to pass and report the PR URL to the owner. If `develop` moves before the merge, repeat step 1 and push. **Do not merge.**

**Checkpoint**: PR 1 is open and green. Phases 6–7 wait until the owner has merged it.

---

## Phase 6: User Story 3 - Shared setup and table-driven cases (Priority: P3) (PR 2)

**Goal**: Repeated tests become named parameter tables, boundary cases are
added that existing tests already state, and every new row is shown to fail
under a deliberate defect.

**Independent Test**: quickstart.md V9 (adding one row adds one named case),
V5 over the PR 2 part of the mutation matrix, and V1–V8.

- [ ] T024 [US3] After PR 1 is merged, run `git fetch origin && git switch develop && git pull --ff-only origin develop && git switch -c feature/001-googletest-restructure`.
- [ ] T025 [US3] In `test/test_ota_updater/test_ota_updater.cpp`, add a `DueCase { uint32_t nowMs; bool due; const char *name; }` with `PrintTo`, and a name generator that returns `info.param.name`. This follows data-model.md `Parameterized case table.Name` and `Parameterized case table.Rule` (research.md R7). Add `class PeriodicCheckDueTest : public OtaUpdaterTest, public ::testing::WithParamInterface<DueCase>`. The test sets `clock.currentMs`, expects `fetchAvailableVersion` `Times(due ? 1 : 0)` with `ReturnsVersion("1.2.3")`, and calls `checkForUpdateIfDue()`. Instantiate the rows `{0,false,"at_0ms_not_due"}`, `{1,false,"at_1ms_not_due"}`, `{99,false,"at_99ms_not_due"}`, `{100,false,"at_100ms_not_due"}`, `{101,true,"at_101ms_due"}` and `{UINT32_MAX,true,"at_uint32_max_due"}`. Delete the tests from O7, O8 and O9. To avoid the "Too many actions" warning, attach the action only when `due` is true (research.md R5).
- [ ] T026 [US3] In `test/test_ota_updater/test_ota_updater.cpp`, add `UpdateDecisionTest`, following data-model.md `Parameterized case table.Name` and `.Rule`, with `DecisionCase { bool fetchOk; const char *available; bool installs; const char *name; }` and the rows `fetch_fails_no_install`, `same_version_no_install` (`"1.2.3"`) and `newer_version_installs` (`"1.2.4"`). Delete the tests from O1, O2 and O3. Do **not** add rows for empty, malformed or older versions (research.md R10; data-model.md "Excluded on purpose").
- [ ] T027 [US3] In `test/test_ota_updater/test_ota_updater.cpp`, add `UpdateStatusTest`, following data-model.md `Parameterized case table.Name` and `.Rule`, with `StatusCase { bool fetchOk; const char *available; bool querySucceeded; bool updateAvailable; const char *expectedAvailable; const char *name; }` and the rows `fetch_fails`, `same_version` and `newer_version`. Each row checks all 4 `OtaStatus` fields and that there is no install (StrictMock). Delete the tests from O4, O5 and O6.
- [ ] T028 [US3] In `test/test_ota_updater/test_ota_updater.cpp`, add `InstallerResultTest`, following data-model.md `Parameterized case table.Name` and `.Rule`, with `::testing::Values(FirmwareUpdateResult::Failed, FirmwareUpdateResult::NoUpdate, FirmwareUpdateResult::Succeeded)` and a name generator that maps them to `failed`, `no_update` and `succeeded`. Each case expects 1 fetch (`"1.2.4"`) and 1 `install(StrEq(FIRMWARE_URL))` returning the parameter. Delete the loop test from O12. Run `pio test -e native`, which must pass. Then commit `test/test_ota_updater/test_ota_updater.cpp` as `refactor(test): parameterize OTA updater tests`; the body maps O1–O9 and O12 to their tables.
- [ ] T029 [US3] In `test/test_ota_updater/test_ota_updater.cpp`, add `ElapsedSinceLastCheckTest`, following data-model.md `Parameterized case table.Name` and `.Rule`, with `ElapsedCase { uint32_t lastCheckMs; uint32_t nowMs; bool due; const char *name; }`. Each case establishes the last check by calling `checkForUpdateIfDue()` at `lastCheckMs` (one expected fetch), runs `VerifyAndClearExpectations`, and then checks `nowMs`. Rows:
  - `{101, 201, false, "last_101_now_201_not_due"}`
  - `{101, 202, true, "last_101_now_202_due"}`
  - `{UINT32_MAX - 10u, UINT32_MAX - 5u, false, "rollover_elapsed_5_not_due"}`
  - `{UINT32_MAX - 10u, 89, false, "rollover_elapsed_100_not_due"}`
  - `{UINT32_MAX - 10u, 90, true, "rollover_elapsed_101_due"}`

  These rows are listed in data-model.md "New cases in PR 2"; the `rollover_elapsed_5_not_due` row closes the M24 gap.
- [ ] T030 [US3] In `test/test_ota_updater/test_ota_updater.cpp`, complete O13 (`ManualCheckDoesNotResetPeriodicCheckTimer`): at 201 ms, add the missing `checkForUpdateIfDue()` call and expect no fetch (data-model.md "Mapping notes").
- [ ] T031 [P] [US3] In `test/test_relay_controller/test_relay_controller.cpp`, add `RelayPinTest`, following data-model.md `Parameterized case table.Name` and `.Rule`: a `TEST_P` with `::testing::Values<uint8_t>(0, 5, 16)` and the names `pin_0`, `pin_5` and `pin_16`. It checks that `begin()`, `turnOn()` and `turnOff()` call `pinMode` and `digitalWrite` with the given pin, in sequence. Do not add tests for the relay state before `begin()` or after power-up (data-model.md "Excluded on purpose").
- [ ] T032 [US3] Run `pio test -e native` and the V2 checks (no `GMOCK WARNING`, case counts equal, no Arduino headers). If a new row fails against unchanged production code, **stop and ask the owner**; it shows an unapproved behavior question (plan.md "PR 2", step 4). Then commit `test/test_ota_updater/test_ota_updater.cpp` and `test/test_relay_controller/test_relay_controller.cpp` as `test: add boundary cases for interval, rollover and relay pin`.
- [ ] T033 [US3] Run the PR 2 part of data-model.md "Mutation matrix" with quickstart.md V5: M01, M11–M13, M15, M16, M18–M20, M22, M24 and M25 against the new rows, on `lib/OtaUpdater/OtaUpdater.cpp` and `lib/RelayController/RelayController.cpp`. Record which rows failed for each, add a coverage line per new row (each needs at least one mutation), and confirm `git diff --ignore-cr-at-eol -- lib/` is empty. Write everything to `specs/001-googletest-migration/evidence.md` (PR 2).
- [ ] T034 [US3] Run quickstart.md V9. Temporarily add `{50, false, "at_50ms_not_due"}` to `PeriodicCheckDueTest`. Expected: exactly one more case, named `…/at_50ms_not_due`, and no other edit is needed (data-model.md `Parameterized case table.Rule`). Then remove the row and record the result in `specs/001-googletest-migration/evidence.md` (PR 2).

**Checkpoint**: US3 is complete. Every original check is still covered, now in tables with readable names, and every new row has failed under a deliberate defect.

---

## Phase 7: PR 2 validation and delivery

- [ ] T035 Run quickstart.md V1–V4, V6–V8, V10 and V11 again (V5 and V9 ran in T033 and T034). Write the final test-to-test mapping (data-model.md, "PR 2 home" column, with the actual test names) and all results into `specs/001-googletest-migration/evidence.md` (PR 2), and commit it as `docs: record PR 2 evidence and final test mapping for 001`.
- [ ] T036 Prepare and open PR 2:
  1. `git fetch origin`. If `origin/develop` has new commits, `git merge origin/develop` and rerun `pio test -e native`.
  2. `git push -u origin feature/001-googletest-restructure` and `gh pr create --base develop --title "test: parameterize native tests and add boundary cases"`.

  The body uses the CONTRIBUTING.md template, with the final mapping, the mutation results (including that M24 is now caught), the evidence by type (upload, on-device and OTA not run, and why), and the excluded cases from data-model.md as known open questions. End it with the Claude Code attribution line. Wait for `test-and-build` and report the URL. If `develop` moves before the merge, repeat step 1 and push. **Do not merge.**

---

## Dependencies and execution order

### Phase dependencies

```text
Phase 1 Setup ──► Phase 2 Foundational ──► Phase 3 US1 ──► Phase 4 US2 ──► Phase 5 PR 1
                                                                                │ (owner merges PR 1)
                                                                                ▼
                                                     Phase 6 US3 ──► Phase 7 PR 2
```

- **US1 depends on Phase 2**: it needs the harness and the doubles.
- **US2 depends on US1**: the mutations need the migrated tests to fail against.
- **US3 depends on PR 1 being merged** (FR-015): it branches from the updated `develop`.

### Inside each phase

- T005 → T006 → T007 (the guard needs the config and `main`). T008 and T009 can run in parallel once T005 is done.
- T010 (relay file) runs in parallel with T011 → T012 (OTA file, sequential because it is the same file).
- T013 → T014 → T015 (validate, then commit).
- T016 → T017 → T018 run sequentially: mutations must never overlap, because each one changes a production file.
- T019 and T020 can run in parallel (different files). Then T021 → T022 → T023.
- T025 → T026 → T027 → T028 → T029 → T030 run sequentially (same file). T031 (relay file) can run in parallel with them.
- T032 → T033 → T034: tests green before mutating, and mutations one at a time.

## Parallel examples

```text
# Phase 2, after T005:
T008  test/mocks/MockHal.h
T009  test/mocks/MockOtaDependencies.h

# Phase 3:
T010  test/test_relay_controller/test_relay_controller.cpp
T011→T012  test/test_ota_updater/test_ota_updater.cpp

# Phase 5:
T019  CLAUDE.md
T020  CONTRIBUTING.md

# Phase 6:
T031  test/test_relay_controller/test_relay_controller.cpp   (alongside T025–T030)
```

Mutations (T016, T017, T033) never run in parallel.

## Implementation strategy

1. **MVP = PR 1 up to the end of US1 (T001–T015).** The suite runs on GoogleTest with the same command, Unity is gone, and the empty-run guard is in place.
2. **PR 1 = US1 and US2 (T001–T023).** This is the first merge: the migration plus mutation evidence that every migrated test catches a defect.
3. **PR 2 = US3 (T024–T036).** Restructure, then extend, each in its own commit, so a reviewer can check the refactor (same 17 checks) separately from the new cases. Then mutation evidence for every new row.

At each checkpoint, `pio test -e native` passes, no production file is
changed, and the firmware sections keep their sizes.
