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

### Native tests

### Mutation matrix

### Firmware build

### Board upload: not run

### On-device: not run

### OTA: not run

Reason for all three: no firmware change (spec FR-012).
