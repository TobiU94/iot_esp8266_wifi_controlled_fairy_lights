# Contract: Native Test Harness

The interface that contributors and CI rely on when they run the host tests.

## Command

| Use | Command |
|---|---|
| All suites (CI, before every PR) | `pio test -e native` (CI: `uv run --frozen pio test -e native`, unchanged) |
| One suite | `pio test -e native -f test_ota_updater` |
| One test or group | `pio test -e native -f test_ota_updater -a "--gtest_filter=OtaUpdaterTest.Manual*"` |
| Random order, repeated | `pio test -e native -a "--gtest_shuffle" -a "--gtest_repeat=10"` (one flag per `-a`) |
| Full output | add `-v` |

## Exit status (the gate)

| Situation | Suite status | `pio test` exit |
|---|---|---|
| All selected tests pass | `PASSED` | 0 |
| Any test fails, including a GoogleMock expectation | `ERRORED` (or `FAILED`) | non-zero |
| No test ran (empty filter, no test linked) | `ERRORED` | non-zero |
| Build or link error | `ERRORED` | non-zero |
| Framework cannot be fetched | error before testing | non-zero |

The program's exit status decides pass or fail. PlatformIO's "N test cases"
line is a report and can undercount after a GoogleMock warning
([research R5](../research.md)).

## Configuration (`[env:native]`)

| Setting | Value | Spec |
|---|---|---|
| `test_framework` | `googletest` | FR-001, FR-002 |
| `lib_deps` | `google/googletest@1.17.0` (exact) | FR-004 |
| `build_flags` | adds `-std=gnu++17` (same as the firmware) | FR-003 |
| unchanged | `platform = native`, `lib_compat_mode = strict`, `-I include`, `-D NATIVE_TEST_BUILD` | |

Firmware environments (`nodemcuv2-*`) are not changed.

## Files

| Path | Role |
|---|---|
| `test/gtest_main.cpp` | The only `main()`. It initializes GoogleMock, runs all tests, returns non-zero when a test fails or when none ran, and holds `static_assert(__cplusplus == 201703L)` |
| `test/mocks/MockHal.h` | `MockHal` ([test-doubles.md](test-doubles.md)) |
| `test/mocks/MockOtaDependencies.h` | `MockVersionSource`, `MockFirmwareInstaller`, `FakeClock` |
| `test/test_<module>/test_<module>.cpp` | Tests. No `main()` and no list of tests |

## Conventions

- Test names: `SuiteName.BehaviourInCamelCase` (for example
  `OtaUpdaterTest.ManualCheckBypassesInterval`). Parameterized rows use
  `snake_case` names that describe the input and the outcome
  (`at_100ms_not_due`).
- Use `EXPECT_*` by default, and `ASSERT_*` only when the rest of the test
  cannot run meaningfully without it.
- Expected value first, actual value second, as in the existing Unity tests.
- No `sleep` and no wall-clock time. Time comes only from `FakeClock`.
- No GoogleMock warnings in a clean run.
