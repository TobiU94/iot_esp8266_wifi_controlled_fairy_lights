# Quickstart: Validate the GoogleTest Migration

Run these checks in the dev container, from the repository root, on the
feature branch. Each result is **native test** or **firmware build** evidence.
None of them is device evidence.

Commands and expected exit codes are in
[contracts/test-harness.md](contracts/test-harness.md). The test mapping is in
[data-model.md](data-model.md).

## Prerequisites

- Network access on the first run (PlatformIO fetches `google/googletest@1.17.0`).
- Baseline before the change (2026-12-12): native tests 17 of 17 passed. The
  release build's section sizes are listed in [research R8](research.md).

## V1: The suite passes with the same command (US1, SC-002)

```bash
time pio test -e native
```

Expected: exit 0, all suites `PASSED`, and a duration of at most 30 s on a
warm cache. Record PlatformIO's reported duration. After PR 1 there are 17
tests. After PR 2 there are at least as many as the mapping table lists.
"No network after the first fetch" follows from the exact version pin; label
it as reasoning, not as a tested result (spec SC-002).

## V2: Case counts agree, and there are no GoogleMock warnings (research R5)

```bash
pio test -e native -v 2>&1 | tee .pio/native.log
grep -c "GMOCK WARNING" .pio/native.log           # expected: 0
grep -E "^\[==========\] [0-9]+ tests? from .* ran" .pio/native.log
git grep -nE "Arduino\.h|Esp8266|LightWebServer" -- test/   # expected: no output
```

Expected: the sum of the GoogleTest "N tests … ran" lines equals PlatformIO's
"N test cases" in the summary.

## V3: No Unity left (FR-001)

```bash
git grep -nE "unity\.h|UNITY_BEGIN|RUN_TEST|TEST_ASSERT" -- test/   # expected: no output
git grep -n "int main" -- test/                                     # expected: only test/gtest_main.cpp
```

## V4: Failures are reported and fail the command (US1 AC4, SC-007)

Temporarily break one expectation, for example by changing `IHal::PIN_HIGH` to
`IHal::PIN_LOW` in `RelayControllerTest.TurnOnWritesHigh`:

```bash
pio test -e native -f test_relay_controller; echo "exit=$?"
```

Expected: exit is non-zero, and the output names the test and shows the
expected and actual values. Revert the change afterwards.

## V5: Mutation matrix (US2, FR-016, SC-004, SC-008)

The mutation matrix is in [data-model.md](data-model.md). For **each**
mutation (shown here for M12):

```bash
mkdir -p .pio/mutation
cp lib/OtaUpdater/OtaUpdater.cpp .pio/mutation/OtaUpdater.cpp      # 1. back up (keeps CRLF)
# 2. apply the defect by hand, e.g. delete the `return;` under "Case 1"
pio test -e native -f test_ota_updater 2>&1 | grep -E "\[  FAILED  \]"; echo "exit=${PIPESTATUS[0]}"
cp .pio/mutation/OtaUpdater.cpp lib/OtaUpdater/OtaUpdater.cpp      # 3. restore
cmp .pio/mutation/OtaUpdater.cpp lib/OtaUpdater/OtaUpdater.cpp     # expected: no output
```

Expected: the exit code is non-zero, every test in the row's "Must fail"
column appears among the `[  FAILED  ]` lines, and the failure message names
the unexpected or missing call. Record the failing tests in `evidence.md`.
At the end, every migrated test (and in PR 2 every new row) must have failed
at least once, and `git diff --ignore-cr-at-eol -- lib/` must be empty.
Never use `git checkout` or `git stash` to undo a mutation.

## V6: An empty run fails (FR-010)

```bash
pio test -e native -a "--gtest_filter=DoesNotExist*"; echo "exit=$?"
```

Expected: exit is non-zero, and the output says no tests ran.

## V7: Order independence (FR-011, SC-006)

```bash
pio test -e native -a "--gtest_shuffle" -a "--gtest_repeat=10"
```

Expected: exit 0.

## V8: Single test runs alone (FR-011)

```bash
pio test -e native -f test_ota_updater -a "--gtest_filter=OtaUpdaterTest.ManualCheckDoesNotResetPeriodicCheckTimer"
```

Expected: exit 0, and 1 test ran.

## V9: Adding a table row adds one named case (PR 2, SC-003)

Add one row to `PeriodicCheckDueTest`, for example `{50, false, "at_50ms_not_due"}`,
and change nothing else. Expected: V1 shows one more case, named
`.../at_50ms_not_due`. Remove the row afterwards, unless you meant to keep it.

## V10: Firmware image unchanged (FR-012, SC-005)

```bash
pio run -e nodemcuv2-release
~/.platformio/packages/toolchain-xtensa/bin/xtensa-lx106-elf-size -A .pio/build/nodemcuv2-release/firmware.elf \
  | awk '$1 ~ /^\.(text|text1|irom0\.text|rodata|data|noinit|bss)$/ {print $1, $2}'
git diff --ignore-cr-at-eol --stat develop -- lib/ src/ include/ .github/   # expected: empty
git diff --ignore-cr-at-eol develop -- platformio.ini              # expected: changes inside [env:native] only
```

Expected: every section size equals the baseline in research R8, and no
production files or firmware environments have changed. Don't compare
`firmware.bin` hashes: the binary embeds its build time, so two builds of the
same code differ (research R8).

## V11: Workflows still lint

```bash
actionlint
```

## What is not validated here

No board upload, no on-device check, and no OTA cycle. The firmware is
unchanged, so the pull requests must state these were **not run** and why.
