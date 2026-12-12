# Evidence: Host Test Suite on GoogleTest and GoogleMock

Every result is labeled with its evidence type (constitution, Principle VII):
**native test**, **firmware build**, **board upload** or **on-device**.
All runs are in the dev container: PlatformIO 6.2.0, host g++ 11.4, xtensa
GCC 10.3.0.

## Baseline (2026-12-12, `develop` at `df4bba0`, before any change)

### Native tests

- `pio test -e native`: **17 test cases, 17 succeeded**
  (`test_ota_updater` 14, `test_relay_controller` 3), in 00:00:05.398
  (PlatformIO's reported duration).

### Mutation matrix

Not applicable to the baseline.

### Firmware build

- `pio run -e nodemcuv2-release`: SUCCESS. The version strings are empty
  locally; CI injects them.
- Section sizes (`xtensa-lx106-elf-size -A firmware.elf`), equal to
  research.md R8:

  | Section | Bytes |
  |---|---|
  | `.text` | 468 |
  | `.text1` | 27983 |
  | `.irom0.text` | 457436 |
  | `.rodata` | 4528 |
  | `.data` | 1524 |
  | `.noinit` | 60 |
  | `.bss` | 26528 |

### Board upload: not run

### On-device: not run

### OTA: not run

Reason for all three: this feature changes no firmware (spec FR-012).

## PR 1 (`feature/001-googletest-migration`)

### Native tests

- **T007, empty-run guard, shown failing first.** A temporary suite
  `test/test_harness_guard/` contained only `#include <gtest/gtest.h>`.
  `pio test -e native -f test_harness_guard` gave `ERRORED`, exit 1, and the
  program printed `ERROR: no tests ran`. Run directly,
  `.pio/build/native/program` also exited 1. The folder was then deleted.
- **PlatformIO quirk (observed in T007):** PlatformIO reports *any* non-zero
  exit code as a signal number (`platformio/test/runners/readers/native.py`,
  `raise_for_status`), so exit code 1 appears as
  `Program received signal SIGHUP (Hangup)`. The program wasn't sent a
  signal. A failing test exits 1 and shows the same message. This is
  cosmetic; the run still fails as it should.
- **T013, V1–V3: the migrated suite.** `pio test -e native -v`: exit 0,
  **17 test cases, 17 succeeded**. GoogleTest's own counts ("14 tests from 1
  test suite ran", "3 tests from 1 test suite ran") equal PlatformIO's 17.
  `GMOCK WARNING` appears 0 times, and no compiler warnings or errors were
  printed. `git grep` finds no Unity left (`unity.h`, `UNITY_BEGIN`,
  `RUN_TEST`, `TEST_ASSERT`), only one `main` (`test/gtest_main.cpp`), and no
  Arduino or adapter headers in `test/`.
- **Duration (SC-002, limit 30 s).** First run 40.6 s, including the one-time
  compile of GoogleTest. Warm runs: 26.7 s and 27.4 s, so the limit holds.
  This is much slower than the 5.4 s baseline. A build with nothing to
  recompile still takes about 11 s per suite (`--without-testing`: 12.4 s;
  `pio --version`: 0.2 s; the test program itself: 0.04 s). The time goes into
  PlatformIO/SCons up-to-date checks over the GoogleTest sources.
  `SCONSFLAGS=--implicit-cache` didn't help (11.2–11.4 s). The cost grows
  with each additional suite folder. **Known limitation.**
- **Offline (SC-002).** "No network after the first fetch" is *reasoning*,
  not tested: `google/googletest@1.17.0` is pinned exactly, so there is
  nothing to update.
- **T014, V4: a broken test fails.** Temporarily expecting
  `digitalWrite(5, PIN_LOW)` instead of `PIN_HIGH` in `TurnOnWritesHigh` gave
  exit 1 and `[  FAILED  ] RelayControllerTest.TurnOnWritesHigh`. The output
  showed "Unexpected mock function call … digitalWrite(5, 1)" with expected
  and actual argument ("Expected arg #1: is equal to '\0' / Actual: '\x1'"),
  and the unmet expectation ("never called - unsatisfied"). The file was
  restored from a copy (`cmp` identical). This is the local evidence for
  SC-007: CI runs the same command and fails on its non-zero exit.
- **T014, V6: an empty run fails.** `-a "--gtest_filter=DoesNotExist*"`: both
  suites `ERRORED`, `ERROR: no tests ran`, exit 1.
- **T014, V7: random order.** `-a "--gtest_shuffle" -a "--gtest_repeat=10"`:
  exit 0, 170 test cases, 170 succeeded (17 × 10), 0 `FAILED`.
- **T014, V8: one test alone.**
  `-f test_ota_updater -a "--gtest_filter=OtaUpdaterTest.ManualCheckDoesNotResetPeriodicCheckTimer"`:
  exit 0, 1 test case.

### Mutation matrix

**Native test** evidence, 2026-12-12, on commit `40c7a95`. Each defect from
data-model.md "Mutation matrix" was applied to a byte copy of the production
file, the suite was run (`pio test -e native -f <suite> -v`), and the file
was restored from the copy. After every run the file was byte-identical to
the original, and at the end `git diff --ignore-cr-at-eol -- lib/` was empty.
Every run exited 1 with no build error. "Extra" lists tests that failed
beyond the matrix's "Must fail" (allowed).

| ID | Defect (summary) | Failed tests | Must fail met? |
|---|---|---|---|
| M01 | `begin()` without `pinMode` | R1, R2, R3 | ✅ |
| M02 | `turnOn()` writes LOW | R2, R3 | ✅ |
| M03 | `turnOff()` writes HIGH | R1, R3; extra R2 | ✅ |
| M04 | `turnOn()` doesn't set `_isOn` | R2 | ✅ |
| M05 | `turnOff()` doesn't clear `_isOn` | R3 | ✅ |
| M10 | version from `gitCommitHash` | O0 | ✅ |
| M11 | no `return` after failed fetch | O1 ("called more times than expected" on `install`) | ✅ |
| M12 | no `return` for matching versions | O2, O9, O10, O11, O13 ("Uninteresting mock function call" on `install`) | ✅ |
| M13 | no `install` call | O3, O12 ("never called - unsatisfied") | ✅ |
| M14 | `install("")` | O3, O12 ("Unexpected mock function call") | ✅ |
| M15 | `updateAvailable` set even when the query failed | O4 | ✅ |
| M16 | `==` instead of `!=` in status | O5, O6 | ✅ |
| M17 | `currentVersion` initialized to `""` | O4, O5, O6 | ✅ |
| M18 | periodic check always runs | O7, O8; extra O11 | ✅ |
| M19 | `>=` instead of `>` | O8 | ✅ |
| M20 | periodic check never calls `checkForUpdate()` | O9, O11, O13 | ✅ |
| M21 | `checkForUpdateNow()` does nothing | O10, O13 | ✅ |
| M22 | elapsed time not rollover-safe (`now >= last && …`) | O11 | ✅ |
| M23 | manual check resets the periodic timer | O13 | ✅ |
| M26 | `install` called twice | O3, O12 ("called more times than expected") | ✅ |

**Coverage: each migrated test failed under at least one defect (FR-016, SC-008)**

| Test | Failed under |
|---|---|
| R1 `BeginConfiguresPinAsOutputAndTurnsOff` | M01, M03 |
| R2 `TurnOnWritesHigh` | M01, M02, M03, M04 |
| R3 `TurnOffWritesLow` | M01, M02, M03, M05 |
| O0 `CurrentVersionComesFromBuildInfo` | M10 |
| O1 `CheckForUpdateDoesNotInstallIfVersionFetchFails` | M11 |
| O2 `CheckForUpdateDoesNotInstallIfVersionsMatch` | M12 |
| O3 `CheckForUpdateTriggersInstallIfVersionMismatch` | M13, M14, M26 |
| O4 `UpdateStatusReportsFetchFailure` | M15, M17 |
| O5 `UpdateStatusReportsMatchingVersion` | M16, M17 |
| O6 `UpdateStatusReportsAvailableUpdate` | M16, M17 |
| O7 `PeriodicCheckDoesNotRunBeforeInterval` | M18 |
| O8 `PeriodicCheckDoesNotRunAtExactInterval` | M18, M19 |
| O9 `PeriodicCheckRunsAfterInterval` | M12, M20 |
| O10 `ManualCheckBypassesInterval` | M12, M21 |
| O11 `PeriodicCheckPreservesRolloverSafeElapsedTime` | M12, M18, M20, M22 |
| O12 `InstallerResultIsNotConfusedWithVersionDecision` | M13, M14, M26 |
| O13 `ManualCheckDoesNotResetPeriodicCheckTimer` | M12, M20, M21, M23 |

**T018, test doubles vs contracts/test-doubles.md** (review): every fetch
failure in the tests is `Return(false)` and leaves the out-parameter
untouched. Every installer return value is a `FirmwareUpdateResult`
enumerator. `FakeClock::millis()` is `const override`. The old counter and
`last*` fields are gone. No deviation was found.

### Firmware build

**Firmware build** evidence, T022, on commit `a4ada56`:

- `pio run -e nodemcuv2-release`: SUCCESS. RAM 32,580 B and Flash
  491,939 B, the same as the baseline.
- Section sizes, all **equal to the baseline**: `.text` 468, `.text1` 27983,
  `.irom0.text` 457436, `.rodata` 4528, `.data` 1524, `.noinit` 60,
  `.bss` 26528.
- `git diff --ignore-cr-at-eol --stat develop -- lib/ src/ include/ .github/`
  is empty: no production file and no workflow changed.
- `git diff --ignore-cr-at-eol develop -- platformio.ini`: one hunk, only
  additions inside `[env:native]`. The firmware environments are unchanged.
- `actionlint`: pass.
- No `firmware.bin` hash comparison: the binary embeds its build time and is
  not reproducible (research.md R8).

### CI (PR #49)

- `test-and-build` **passed** in 51 s on commit `2950ab1`
  (run 48921302696). CI installed `google/googletest @ 1.17.0`, the native
  tests gave **17 test cases: 17 succeeded in 13.2 s**, and the
  `nodemcuv2-release` build succeeded.

### Board upload: not run

### On-device: not run

### OTA: not run

Reason for all three: no firmware change (spec FR-012). Firmware sections are
unchanged; see "Firmware build".

## PR 2 (`feature/001-googletest-restructure`)

Branched from `develop` at `6672406` (PR #49 merged). Commits: `e75da85`
(refactor: tables for O1–O9 and O12, same checks) and `69d3c1b` (new
boundary rows, O13 call at 201 ms, `RelayPinTest`).

### Native tests

**Native test** evidence, 2026-12-12, on commit `69d3c1b`.

- **After the refactor (`e75da85`).** `pio test -e native -v`: exit 0,
  **19 test cases, 19 succeeded**. 19 instead of 17 because O12's three loop
  iterations are now three named cases. The first version printed three
  GCC `-Wsubobject-linkage` warnings (row structs in the anonymous
  namespace, stored by GoogleTest in a class with external linkage); the
  structs moved to `namespace ota_cases`, and the committed version builds
  with 0 compiler warnings.
- **T032, V2: with the boundary rows.** exit 0, **30 test cases, 30
  succeeded**. GoogleTest's own counts (24 + 6 tests ran) equal
  PlatformIO's 30. `GMOCK WARNING`: 0. Compiler `warning:`: 0. No Arduino or
  adapter headers in `test/`. Every new row passed against unchanged
  production code, so no row raised a behavior question for the owner.
- **V1, duration (SC-002, limit 30 s).** Warm runs: 23.9 s and 26.9 s
  (PlatformIO's reported time). Within the limit; the per-suite overhead from
  PR 1 (known limitation) is unchanged, since no suite folder was added.
- **V3.** No Unity left; the only `main` is `test/gtest_main.cpp`.
- **V4, a broken test fails.** The same temporary edit as in PR 1
  (`TurnOnWritesHigh` expects `PIN_LOW`): exit 1,
  `RelayControllerTest.TurnOnWritesHigh … [FAILED]`. File restored (`cmp`
  identical).
- **V6, empty run.** `-a "--gtest_filter=DoesNotExist*"`: both suites
  `ERRORED`, exit 1.
- **V7, random order.** `--gtest_shuffle --gtest_repeat=10`: exit 0,
  **300 test cases, 300 succeeded** (30 × 10), 0 `FAILED`.
- **V8, one test alone.**
  `--gtest_filter=OtaUpdaterTest.ManualCheckDoesNotResetPeriodicCheckTimer`:
  exit 0, 1 test case. A single table row works the same way:
  `--gtest_filter=*rollover_elapsed_5_not_due`: exit 0, 1 test case.
- **T034, V9, adding a row (SC-003).** Temporarily added
  `DueCase{50, false, "at_50ms_not_due"}` to `PeriodicCheckDueTest`: a
  one-line diff, and `-f test_ota_updater` ran **25** cases instead of 24,
  including `Interval/PeriodicCheckDueTest.RunsOnlyAfterInterval/at_50ms_not_due`
  (OK). No other edit was needed. The file was restored from a copy (`cmp`
  identical).

### Final test-to-test mapping

GoogleTest names are `<prefix>/<Suite>.<Test>/<row>` for tables.

| # | Original (Unity) | PR 2 home |
|---|---|---|
| R1 | `test_begin_configures_pin_as_output_and_turns_off` | `RelayControllerTest.BeginConfiguresPinAsOutputAndTurnsOff` |
| R2 | `test_turnOn_writes_high` | `RelayControllerTest.TurnOnWritesHigh` |
| R3 | `test_turnOff_writes_low` | `RelayControllerTest.TurnOffWritesLow` |
| O0 | `test_current_version_comes_from_build_info` | `OtaUpdaterTest.CurrentVersionComesFromBuildInfo` |
| O1 | `test_check_for_updates_does_not_install_if_version_fetch_fails` | `Versions/UpdateDecisionTest.InstallsOnlyForDifferentVersion/fetch_fails_no_install` |
| O2 | `test_check_for_update_does_not_install_if_versions_match` | `Versions/UpdateDecisionTest.InstallsOnlyForDifferentVersion/same_version_no_install` |
| O3 | `test_check_for_update_triggers_install_if_version_mismatch` | `Versions/UpdateDecisionTest.InstallsOnlyForDifferentVersion/newer_version_installs` |
| O4 | `test_update_status_reports_fetch_failure` | `Versions/UpdateStatusTest.ReportsAllFieldsWithoutInstalling/fetch_fails` |
| O5 | `test_update_status_reports_matching_version` | `Versions/UpdateStatusTest.ReportsAllFieldsWithoutInstalling/same_version` |
| O6 | `test_update_status_reports_available_update` | `Versions/UpdateStatusTest.ReportsAllFieldsWithoutInstalling/newer_version` |
| O7 | `test_periodic_check_does_not_run_before_interval` | `Interval/PeriodicCheckDueTest.RunsOnlyAfterInterval/at_99ms_not_due` |
| O8 | `test_periodic_check_does_not_run_at_exact_interval` | `Interval/PeriodicCheckDueTest.RunsOnlyAfterInterval/at_100ms_not_due` |
| O9 | `test_periodic_check_runs_after_interval` | `Interval/PeriodicCheckDueTest.RunsOnlyAfterInterval/at_101ms_due` |
| O10 | `test_manual_check_bypasses_interval` | `OtaUpdaterTest.ManualCheckBypassesInterval` |
| O11 | `test_periodic_check_preserves_rollover_safe_elapsed_time` | `OtaUpdaterTest.PeriodicCheckPreservesRolloverSafeElapsedTime` |
| O12 | `test_installer_result_is_not_confused_with_version_decision` | `Results/InstallerResultTest.IsNotConfusedWithVersionDecision/{failed,no_update,succeeded}` |
| O13 | `test_manual_check_does_not_reset_periodic_check_timer` | `OtaUpdaterTest.ManualCheckDoesNotResetPeriodicCheckTimer` (now calls `checkForUpdateIfDue()` at 201 ms) |

New rows (no Unity original): `Interval/PeriodicCheckDueTest…/at_0ms_not_due`,
`…/at_1ms_not_due`, `…/at_uint32_max_due`; all five
`Interval/ElapsedSinceLastCheckTest.RunsOnlyAfterIntervalSinceLastCheck/*`
rows; `Pins/RelayPinTest.WritesToGivenPin/{pin_0,pin_5,pin_16}`.

### Mutation matrix

**Native test** evidence, 2026-12-12, on commit `69d3c1b`, with the same
procedure as PR 1 (quickstart.md V5). Each file was byte-identical to the
original after every run, and at the end `git diff --ignore-cr-at-eol -- lib/`
was empty. Every mutation gave exit 1; none caused a build error.

Row names below drop the `<prefix>/<Suite>.<Test>/` part where the table is
clear from the "Must fail" column of data-model.md.

| ID | Must fail (data-model.md) | Failed | Result |
|---|---|---|---|
| M01 | `RelayPinTest/pin_5` | `pin_0`, `pin_5`, `pin_16`, R1, R2, R3 | pass |
| M11 | `fetch_fails_no_install` | `fetch_fails_no_install` | pass |
| M12 | `same_version_no_install` | `same_version_no_install`; also `at_101ms_due`, `at_uint32_max_due`, all 5 `ElapsedSinceLastCheckTest` rows, O10, O11, O13 | pass |
| M13 | `newer_version_installs`; `InstallerResultTest/failed`, `…/no_update`, `…/succeeded` | exactly those 4 | pass |
| M15 | `UpdateStatusTest/fetch_fails` | `fetch_fails` | pass |
| M16 | `UpdateStatusTest/same_version`, `…/newer_version` | exactly those 2 | pass |
| M18 | `at_0ms_not_due`, `at_1ms_not_due`, `at_99ms_not_due`, `at_100ms_not_due` | those 4; also `last_101_now_201_not_due`, `rollover_elapsed_5_not_due`, `rollover_elapsed_100_not_due`, O11, O13 | pass |
| M19 | `at_100ms_not_due`, `last_101_now_201_not_due`, `rollover_elapsed_100_not_due`, O13 (with the 201 ms call) | exactly those 4 | pass |
| M20 | `at_101ms_due`, `at_uint32_max_due`, `last_101_now_202_due` | those 3; also the other 4 `ElapsedSinceLastCheckTest` rows (their setup check fetches nothing), O11, O13 | pass |
| M22 | `rollover_elapsed_101_due` | `rollover_elapsed_101_due`, O11 | pass |
| M24 | `rollover_elapsed_5_not_due` | `rollover_elapsed_5_not_due` only | pass: **the gap O11 left is closed** |
| M25 | `RelayPinTest/pin_0`, `…/pin_16` | exactly those 2 | pass |

O13 under M19 shows that the 201 ms call added in PR 2 checks something:
in PR 1, M19 only failed O8.

**Coverage: every table row failed under at least one mutation.**

| Row | Mutations that made it fail |
|---|---|
| `UpdateDecisionTest/fetch_fails_no_install` | M11 |
| `UpdateDecisionTest/same_version_no_install` | M12 |
| `UpdateDecisionTest/newer_version_installs` | M13 |
| `UpdateStatusTest/fetch_fails` | M15 |
| `UpdateStatusTest/same_version` | M16 |
| `UpdateStatusTest/newer_version` | M16 |
| `PeriodicCheckDueTest/at_0ms_not_due` | M18 |
| `PeriodicCheckDueTest/at_1ms_not_due` | M18 |
| `PeriodicCheckDueTest/at_99ms_not_due` | M18 |
| `PeriodicCheckDueTest/at_100ms_not_due` | M18, M19 |
| `PeriodicCheckDueTest/at_101ms_due` | M12, M20 |
| `PeriodicCheckDueTest/at_uint32_max_due` | M12, M20 |
| `ElapsedSinceLastCheckTest/last_101_now_201_not_due` | M12, M18, M19, M20 |
| `ElapsedSinceLastCheckTest/last_101_now_202_due` | M12, M20 |
| `ElapsedSinceLastCheckTest/rollover_elapsed_5_not_due` | M12, M18, M20, **M24** |
| `ElapsedSinceLastCheckTest/rollover_elapsed_100_not_due` | M12, M18, M19, M20 |
| `ElapsedSinceLastCheckTest/rollover_elapsed_101_due` | M12, M20, M22 |
| `InstallerResultTest/failed`, `…/no_update`, `…/succeeded` | M13 |
| `RelayPinTest/pin_0`, `…/pin_16` | M01, M25 |
| `RelayPinTest/pin_5` | M01 |

The unchanged `TEST_F`s keep their PR 1 coverage; of them, R1–R3, O10, O11
and O13 also failed again here. O0 was not re-mutated (M10 is a PR 1 row,
and O0 is unchanged).

### Firmware build

**Firmware build** evidence, on commit `69d3c1b`:

- `pio run -e nodemcuv2-release`: SUCCESS. RAM 32,580 B and Flash
  491,939 B, the same as the baseline.
- Section sizes, all **equal to the baseline**: `.text` 468, `.text1` 27983,
  `.irom0.text` 457436, `.rodata` 4528, `.data` 1524, `.noinit` 60,
  `.bss` 26528.
- `git diff --ignore-cr-at-eol --stat develop -- lib/ src/ include/ .github/ platformio.ini`
  is empty: PR 2 changes only `test/` and `specs/`.
- `actionlint`: pass.

### CI (PR #50)

- `test-and-build` **passed** in 49 s on commit `537b9c7`
  (run 48955185230): **30 test cases: 30 succeeded in 16.2 s**, and the
  `nodemcuv2-release` build succeeded. It passed again on `ef647bc`
  (run 48955306962, 1 min 3 s).

### Board upload: not run

### On-device: not run

### OTA: not run

Reason for all three: no firmware change (spec FR-012). Firmware sections are
unchanged; see "Firmware build".
