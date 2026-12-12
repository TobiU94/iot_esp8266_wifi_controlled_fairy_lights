# Data Model: Host Test Suite on GoogleTest and GoogleMock

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md)

This feature has no runtime data. Its "entities" are the parts of the test
suite and the mapping that reviewers use as evidence (spec FR-005).

## Entities

### Test suite (folder)

| Field | Value |
|---|---|
| Location | `test/test_<module>/` (one folder per core module, as today) |
| Build unit | PlatformIO builds each folder as its own program, together with `test/gtest_main.cpp` |
| Contains | Test sources only. There is no `main()` and no test list |
| Rule | Must not include Arduino headers or adapter headers (`lib/Hal/Esp8266Hal.h`, `lib/Esp8266Ota/`, `lib/LightWebServer/`) |

Suites: `test_relay_controller`, `test_ota_updater`.

### Fixture (test group)

| Field | Value |
|---|---|
| Form | A class derived from `::testing::Test`, used with `TEST_F` |
| Owns | Fresh test doubles and the object under test, rebuilt for every test |
| Rule | No `static` or global mutable state. Every test passes alone and in shuffled order (FR-011) |

Fixtures: `RelayControllerTest` (a `StrictMock<MockHal>`, a `RelayController`
on pin 5) and `OtaUpdaterTest`. `OtaUpdaterTest` holds a `BuildInfo{"1.2.3",
…}`, a `StrictMock<MockVersionSource>`, a `StrictMock<MockFirmwareInstaller>`,
a `FakeClock`, and an `OtaUpdater` with URL `FIRMWARE_URL` and an interval of
100 ms.

### Parameterized case table (PR 2)

| Field | Value |
|---|---|
| Form | A parameter struct and `TEST_P` plus `INSTANTIATE_TEST_SUITE_P` |
| Name | Each row has a readable name from a name generator. The struct has `PrintTo`, so failures print fields, not bytes (research R7) |
| Rule | Adding a row adds one named case and needs no other edit (SC-003) |

### Test double

Defined in [contracts/test-doubles.md](contracts/test-doubles.md): `MockHal`,
`MockVersionSource`, `MockFirmwareInstaller`, `FakeClock`.

### Test-to-test mapping

Each original Unity test maps to exactly one GoogleTest test in PR 1, and to
its final home in PR 2. "Checks" lists what the original asserts. The
replacement must assert at least that.

| # | Original (Unity) | Checks | PR 1 replacement (one to one) | PR 2 home |
|---|---|---|---|---|
| R1 | `test_begin_configures_pin_as_output_and_turns_off` | pin 5 set to OUTPUT; last write LOW; `isOn()` false | `RelayControllerTest.BeginConfiguresPinAsOutputAndTurnsOff` | unchanged `TEST_F` |
| R2 | `test_turnOn_writes_high` | last write HIGH; `isOn()` true | `RelayControllerTest.TurnOnWritesHigh` | unchanged `TEST_F` |
| R3 | `test_turnOff_writes_low` | last write LOW after ON; `isOn()` false | `RelayControllerTest.TurnOffWritesLow` | unchanged `TEST_F` |
| O0 | `test_current_version_comes_from_build_info` | version is `"1.2.3"` | `OtaUpdaterTest.CurrentVersionComesFromBuildInfo` | unchanged `TEST_F` |
| O1 | `test_check_for_updates_does_not_install_if_version_fetch_fails` | 1 fetch, 0 installs | `OtaUpdaterTest.CheckForUpdateDoesNotInstallIfVersionFetchFails` | `UpdateDecisionTest` row `fetch_fails_no_install` |
| O2 | `test_check_for_update_does_not_install_if_versions_match` | 1 fetch, 0 installs | `OtaUpdaterTest.CheckForUpdateDoesNotInstallIfVersionsMatch` | `UpdateDecisionTest` row `same_version_no_install` |
| O3 | `test_check_for_update_triggers_install_if_version_mismatch` | 1 fetch, 1 install with `FIRMWARE_URL` | `OtaUpdaterTest.CheckForUpdateTriggersInstallIfVersionMismatch` | `UpdateDecisionTest` row `newer_version_installs` |
| O4 | `test_update_status_reports_fetch_failure` | `querySucceeded` false, `updateAvailable` false, current `"1.2.3"`, available empty | `OtaUpdaterTest.UpdateStatusReportsFetchFailure` | `UpdateStatusTest` row `fetch_fails` |
| O5 | `test_update_status_reports_matching_version` | 1 fetch; succeeded; not available; current and available `"1.2.3"`; 0 installs | `OtaUpdaterTest.UpdateStatusReportsMatchingVersion` | `UpdateStatusTest` row `same_version` |
| O6 | `test_update_status_reports_available_update` | 1 fetch; succeeded; available; `"1.2.3"`/`"1.2.4"`; 0 installs | `OtaUpdaterTest.UpdateStatusReportsAvailableUpdate` | `UpdateStatusTest` row `newer_version` |
| O7 | `test_periodic_check_does_not_run_before_interval` | at 99 ms: 0 fetches, 0 installs | `OtaUpdaterTest.PeriodicCheckDoesNotRunBeforeInterval` | `PeriodicCheckDueTest` row `at_99ms_not_due` |
| O8 | `test_periodic_check_does_not_run_at_exact_interval` | at 100 ms: 0 fetches, 0 installs | `OtaUpdaterTest.PeriodicCheckDoesNotRunAtExactInterval` | `PeriodicCheckDueTest` row `at_100ms_not_due` |
| O9 | `test_periodic_check_runs_after_interval` | at 101 ms: 1 fetch, 0 installs | `OtaUpdaterTest.PeriodicCheckRunsAfterInterval` | `PeriodicCheckDueTest` row `at_101ms_due` |
| O10 | `test_manual_check_bypasses_interval` | at 99 ms, manual: 1 fetch, 0 installs | `OtaUpdaterTest.ManualCheckBypassesInterval` | unchanged `TEST_F` |
| O11 | `test_periodic_check_preserves_rollover_safe_elapsed_time` | checks at `UINT32_MAX-10`, then 20 (not due), then 100 (due): fetch counts 1, 1, 2 | `OtaUpdaterTest.PeriodicCheckPreservesRolloverSafeElapsedTime` | unchanged `TEST_F` (sequence), plus new `ElapsedSinceLastCheckTest` rows |
| O12 | `test_installer_result_is_not_confused_with_version_decision` | for Failed, NoUpdate, Succeeded: 1 fetch, 1 install with `FIRMWARE_URL` | `OtaUpdaterTest.InstallerResultIsNotConfusedWithVersionDecision` (keeps the loop; one fixture per iteration via a helper) | `InstallerResultTest` with `::testing::Values(Failed, NoUpdate, Succeeded)` |
| O13 | `test_manual_check_does_not_reset_periodic_check_timer` | periodic at 101 (1), manual at 150 (2), at 201 still 2, periodic at 202 (3) | `OtaUpdaterTest.ManualCheckDoesNotResetPeriodicCheckTimer` | unchanged `TEST_F` |

**Mapping notes**

- **O12 in PR 1**: GoogleTest constructs a fixture once per test, so the
  loop body builds its own doubles in each iteration. The fixture's members
  stay unused there and make no calls, so `StrictMock` stays silent. PR 2
  replaces the loop with `Values(...)`.
- **Stricter, not weaker**: `StrictMock` adds "no other call" to every test.
  For example, O4 now also fails on an install call, and R1 checks the order
  `pinMode` → `digitalWrite(LOW)` through `InSequence`. The current code
  already behaves this way (`RelayController::begin`, `OtaUpdater`), so
  these extra checks pass. If one doesn't, that is a finding to report, not
  something to loosen silently.
- **O13 line "at 201 still 2"**: the original sets the clock to 201 ms and
  asserts the count again without calling `checkForUpdateIfDue()`, so that
  assertion checks nothing new. PR 1 keeps it one to one: set
  `clock.currentMs = 201`, call `::testing::Mock::VerifyAndClearExpectations(&versionSource)`
  and add no new expectation, so a fetch at that point would fail as
  unexpected. PR 2 adds the missing call (expected: no fetch at 201 ms; the
  boundary is strict) and states this in the PR.

## New cases in PR 2 (boundary, Principle II)

Only behavior that an existing test or the spec already states is added. The
code's current behavior is not approval (constitution, Principle V and
Safety and Release Constraints).

| Table | Rows (examples) | Already stated by |
|---|---|---|
| `PeriodicCheckDueTest` | 0 ms, 1 ms, 99, 100, 101, `UINT32_MAX` (from start) | O7–O9 (strict `>` boundary) |
| `ElapsedSinceLastCheckTest` | last check at 101, now 201 → not due; now 202 → due. Last check at `UINT32_MAX-10`: now `UINT32_MAX-5` → elapsed 5 not due; now 89 → elapsed 100 not due; now 90 → elapsed 101 due | O11 and O13 (rollover-safe elapsed time, strict boundary) |
| `UpdateDecisionTest` | `fetch_fails`, `same_version`, `newer_version` | O1–O3 |
| `InstallerResultTest` | `Failed`, `NoUpdate`, `Succeeded` | O12 |
| `RelayPinTest` | pins 0, 5, 16: `begin`/`turnOn`/`turnOff` write to the given pin | R1–R3 (pin passed through) |

**Excluded on purpose** (unapproved or not specified; each needs its own
spec or bug assessment first):
- Install decision for empty, malformed or older versions (research R10).
- Whether a failed periodic fetch waits a full interval before the next try
  (today `_lastCheckMs` is updated before the fetch).
- Relay state before `begin()`, and after power-up or reboot (constitution
  follow-up).

## Mutation matrix (FR-016)

Each mutation is a deliberate, temporary defect in production code. It is
applied, the named suite is run, the failing tests are recorded, and the file
is restored byte for byte (procedure: quickstart.md V5). A mutation is
**never committed**.

Rules:
- Every test listed under "Must fail" must fail. If one passes, stop and
  report it: either the test or this matrix is wrong.
- Every migrated test (R1–R3, O0–O13) and every PR 2 row must appear under
  "Must fail" at least once. The tables below satisfy this.
- Other tests may fail too; record them, but they are not required.

### PR 1: `lib/RelayController/RelayController.cpp` (suite `test_relay_controller`)

| ID | Temporary defect | Must fail |
|---|---|---|
| M01 | `begin()`: delete the `pinMode` call | R1, R2, R3 |
| M02 | `turnOn()`: write `IHal::PIN_LOW` instead of `PIN_HIGH` | R2, R3 |
| M03 | `turnOff()`: write `IHal::PIN_HIGH` instead of `PIN_LOW` | R1, R3 |
| M04 | `turnOn()`: delete `_isOn = true;` | R2 |
| M05 | `turnOff()`: delete `_isOn = false;` | R3 |

### PR 1: `lib/OtaUpdater/OtaUpdater.cpp` (suite `test_ota_updater`)

| ID | Temporary defect | Must fail |
|---|---|---|
| M10 | `getCurrentFirmwareVersion()` returns `_buildInfo.gitCommitHash` | O0 |
| M11 | `checkForUpdate()`, Case 0: delete `return;` after a failed fetch | O1 |
| M12 | `checkForUpdate()`, Case 1: delete `return;` for matching versions | O2, O9, O10, O11, O13 |
| M13 | `checkForUpdate()`, Case 2: delete the `install` call | O3, O12 |
| M14 | `checkForUpdate()`: call `install("")` instead of `install(_firmwareUrl)` | O3, O12 |
| M15 | `getUpdateStatus()`: compute `updateAvailable` outside the `if (status.querySucceeded)` | O4 |
| M16 | `getUpdateStatus()`: `==` instead of `!=` | O5, O6 |
| M17 | `getUpdateStatus()`: initialize `currentVersion` with `""` | O4, O5, O6 |
| M18 | `checkForUpdateIfDue()`: remove the `if`, so it always checks | O7, O8 |
| M19 | `checkForUpdateIfDue()`: `>=` instead of `>` | O8 |
| M20 | `checkForUpdateIfDue()`: delete the `checkForUpdate();` call | O9, O11, O13 |
| M21 | `checkForUpdateNow()`: empty body | O10, O13 |
| M22 | `checkForUpdateIfDue()`: `if (now >= _lastCheckMs && now - _lastCheckMs > _checkIntervalMs)` (not rollover-safe) | O11 |
| M23 | `checkForUpdateNow()`: also set `_lastCheckMs = _clock.millis();` | O13 |
| M26 | `checkForUpdate()`, Case 2: call `install(_firmwareUrl)` twice | O3, O12 (failure says "called more times than expected"; spec US2 AC2) |

### PR 2: new and restructured rows

| ID | Temporary defect | Must fail |
|---|---|---|
| M01 | as above | `RelayPinTest/pin_5` |
| M11–M13 | as above | `UpdateDecisionTest/fetch_fails_no_install`, `…/same_version_no_install`, `…/newer_version_installs` (one each) |
| M13 | as above | `InstallerResultTest/failed`, `…/no_update`, `…/succeeded` |
| M15, M16 | as above | `UpdateStatusTest/fetch_fails` (M15), `…/same_version` and `…/newer_version` (M16) |
| M18 | as above | `PeriodicCheckDueTest/at_0ms_not_due`, `…/at_1ms_not_due`, `…/at_99ms_not_due`, `…/at_100ms_not_due` |
| M19 | as above | `PeriodicCheckDueTest/at_100ms_not_due`, `ElapsedSinceLastCheckTest/last_101_now_201_not_due`, `…/rollover_elapsed_100_not_due`, `OtaUpdaterTest.ManualCheckDoesNotResetPeriodicCheckTimer` (with the call added at 201 ms) |
| M20 | as above | `PeriodicCheckDueTest/at_101ms_due`, `…/at_uint32_max_due`, `ElapsedSinceLastCheckTest/last_101_now_202_due` |
| M22 | as above | `ElapsedSinceLastCheckTest/rollover_elapsed_101_due` |
| M24 | `checkForUpdateIfDue()`: `if (now > _lastCheckMs + _checkIntervalMs)` (sum wraps) | `ElapsedSinceLastCheckTest/rollover_elapsed_5_not_due` |
| M25 | `RelayController`: call `pinMode` and `digitalWrite` with the literal `5` instead of `_pin` | `RelayPinTest/pin_0`, `…/pin_16` |

M24 is the defect the original O11 cannot catch: with it, all three of
O11's time points still give the expected result. The new row
`rollover_elapsed_5_not_due` closes that gap.
