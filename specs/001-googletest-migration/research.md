# Research: Host Test Suite on GoogleTest and GoogleMock

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md) | **Date**: 2026-12-12

Findings marked **(trial)** come from a throwaway PlatformIO project built in
the dev container on 2026-12-12, with this repository's `lib/` and `include/`
and a sample GoogleTest suite. They are native test runs, not firmware or
device evidence.

## R1. C++ language standard

- **Decision**: Compile the host tests with `-std=gnu++17`, set explicitly in
  `[env:native]`. The shared test `main` holds
  `static_assert(__cplusplus == 201703L)`, so a changed standard fails the
  build instead of going unnoticed.
- **Rationale**: The ESP8266 Arduino framework compiles C++ with
  `-std=gnu++17` (`framework-arduinoespressif8266/tools/platformio-build.py`),
  using xtensa GCC 10.3.0. The host compiler (g++ 11.4) also defaults to
  `gnu++17` (`__cplusplus == 201703L`), but only by accident; making it
  explicit keeps the two builds in step when the dev container's compiler
  changes. GoogleTest 1.17 itself requires C++17.
- **Alternatives considered**:
  - *C++20 or newer for the tests.* Rejected: tests compile the core logic
    sources. A newer standard would accept code that the firmware toolchain
    (GCC 10.3, only partial C++20) rejects, so a green native run would hide a
    broken firmware build.
  - *Leave the host default.* Rejected (spec FR-003): a future image with
    g++ 14 or newer may default to a different standard.
- **Known limit**: `platform = espressif8266` is not pinned in
  `platformio.ini`, so the firmware toolchain (and its standard) can change on
  a platform update. Pinning it changes the firmware build and is out of scope
  here; it is recorded as a follow-up in the plan.

## R2. How GoogleTest is integrated

- **Decision**: Use PlatformIO's built-in GoogleTest runner:
  `test_framework = googletest` in `[env:native]`. The command stays
  `pio test -e native`, and CI's step `uv run --frozen pio test -e native`
  stays unchanged.
- **Rationale**: PlatformIO 6.2.0 (pinned in `uv.lock`) ships
  `platformio/test/runners/googletest.py`. It builds each `test/test_*/` folder
  with GoogleTest and GoogleMock, parses the `[ RUN ]` / `[ OK ]` /
  `[ FAILED ]` lines, and also treats a non-zero program exit as `ERRORED`.
  **(trial)** It worked with `lib_compat_mode = strict`: the library declares
  `"platforms": [..., "native"]` and `"frameworks": "*"`.
- **Alternatives considered**:
  - *A separate CMake/CTest build with FetchContent.* Rejected: it adds a
    second build system, a new CI step, and a new command that the
    constitution (Principle VI), CLAUDE.md and CONTRIBUTING.md would all have
    to rename. It gains nothing the runner lacks for 2 suites.
  - *Keep Unity and add a hand-written mock layer.* Rejected: it doesn't meet
    the spec (FR-001, FR-006, FR-007).

## R3. Pinning the framework version

- **Decision**: `lib_deps = google/googletest@1.17.0` (exact version) in
  `[env:native]` only.
- **Rationale**: The runner adds `google/googletest@^1.17.0` by itself
  (`EXTRA_LIB_DEPS`), which would float to any later 1.x release. **(trial)**
  With the exact pin in `lib_deps`, only 1.17.0 was installed (one copy in
  `.pio/libdeps/native/googletest`). CI caches `.pio` under a key that hashes
  `platformio.ini`, so a pin change refreshes the cache.
- **Alternatives considered**: relying on the runner's caret range. Rejected:
  this would break FR-004 (same version everywhere).

## R4. Test `main()`, exit status and empty runs

- **Decision**: One shared `test/gtest_main.cpp` is compiled into every suite.
  It calls `InitGoogleMock`, runs `RUN_ALL_TESTS()`, and then returns `1` if
  `UnitTest::test_to_run_count() == 0`. Otherwise it returns the result of
  `RUN_ALL_TESTS()`. Suites contain no `main()`.
- **Rationale and trial results**:
  - **(trial)** A file in the `test/` root is compiled into each suite, so one
    `main` serves all suites (FR-006: no central list).
  - **(trial)** A failing test, with `main` returning `RUN_ALL_TESTS()`, makes
    the suite `ERRORED` and `pio test` exit 1. PlatformIO's own example returns
    `0` always and relies only on parsing; this plan does not copy that.
  - **(trial)** A filter that selects no test (`-a "--gtest_filter=Nothing*"`)
    without the guard gives `SKIPPED`, `0 test cases`, **exit 0**, which breaks
    FR-010. With the guard the suite becomes `ERRORED` and the command exits 1.
  - **(trial)** The guard must run *after* `RUN_ALL_TESTS()`: GoogleTest
    applies the filter inside the run, so the count is 0 beforehand.
  - GoogleTest 1.17's `--gtest_fail_if_no_test_linked` only catches "no
    `TEST` linked at all", not "filter selects none"; the guard covers both.

## R5. PlatformIO's result parser and GoogleMock warnings

- **Finding (trial)**: GoogleMock prints warnings (for example "Too many
  actions specified…" or "Uninteresting mock function call") without a
  trailing newline. The next `[       OK ]` line is then glued to the warning
  and PlatformIO's parser drops that case. In the trial, 4 tests ran, but the
  summary said "2 test cases: 2 succeeded". A *failing* case was still caught
  through the exit status (R4), so failures are not lost, but the case count
  in the summary is wrong.
- **Decision**:
  1. Use `StrictMock<>` for contract mocks. This turns uninteresting calls into
     failures rather than warnings. It also fits US2 (an unexpected call fails
     the test).
  2. The suite must emit no `GMOCK WARNING`. The quickstart checks this, and it
     checks that PlatformIO's case count equals GoogleTest's
     `[==========] N tests … ran` line.
  3. The program's exit status is the gate. PlatformIO's case count is a
     report, not evidence.
- **Alternatives considered**: `--gmock_verbose=error` for every run. Rejected
  as the default: it hides the warnings that point to test bugs. It is still
  allowed for diagnosis. **(trial)** With it, all 4 cases were counted.

## R6. Mocks or fakes per contract

- **Decision**:

  | Contract | Test double | Why |
  |---|---|---|
  | `IHal` | `MockHal` (gMock, used as `StrictMock`) | The relay tests check calls (pin, mode, value) and their order |
  | `IVersionSource` | `MockVersionSource` (gMock) | Call count and the returned version or failure are the inputs |
  | `IFirmwareInstaller` | `MockFirmwareInstaller` (gMock) | "install is (not) called, with this URL" is the main check |
  | `IClock` | `FakeClock` (settable `currentMs`) | Tests move time forward; no call expectations are needed (spec FR-007 allows a fake) |

- **Rationale**: The constitution's Principle IX (YAGNI) and the spec's FR-007
  allow both. A gMock for a const getter would only add
  `ON_CALL(...).WillByDefault(Return(...))` noise to every timing test.
  Renaming `MockClock` to `FakeClock` makes its role honest.
- **Contract fidelity (Liskov)**: `FirmwareUpdateResult` values come only from
  the enum. A version-fetch failure is modeled as `Return(false)` with the
  out-parameter untouched, as the real adapter does. The mocks' default
  actions must not invent states the contract doesn't have.

## R7. Parameterized test names

- **Finding (trial)**: Without a name generator or printer, GoogleTest prints
  a struct parameter as raw bytes
  (`GetParam() = 8-byte object <64-00 00-00 …>`).
- **Decision (PR 2)**: Every parameter struct gets a `PrintTo` overload or
  `operator<<`. Every `INSTANTIATE_TEST_SUITE_P` gets a name generator that
  gives readable names (for example `at_100ms_not_due`), which meets FR-009 and
  SC-003.

## R8. Effect on the firmware image

- **Decision**: All changes stay in `[env:native]` and `test/`. The firmware
  environments never build `test/` and never get `googletest` in `lib_deps`.
- **Baseline (firmware build, local, 2026-12-12, version strings empty)**:
  `pio run -e nodemcuv2-release` used RAM 32,580 bytes (39.8%) and Flash
  491,939 bytes (47.1%). Section sizes from
  `xtensa-lx106-elf-size -A .pio/build/nodemcuv2-release/firmware.elf`:

  | Section | Bytes |
  |---|---|
  | `.text` | 468 |
  | `.text1` | 27,983 |
  | `.irom0.text` | 457,436 |
  | `.rodata` | 4,528 |
  | `.data` | 1,524 |
  | `.noinit` | 60 |
  | `.bss` | 26,528 |

  After each pull request the same local build must show the same section
  sizes (SC-005).
- **The binary is not reproducible (firmware build, 2026-12-12).** Two clean
  builds of the same code gave different `firmware.bin` hashes (`47fa3361…`
  and `712550cc…`). A third clean build differed from the second in 9 bytes
  (`cmp -l`), and `strings` shows an embedded build date and time
  (`Dec 12 2026 02:19:30`) from the ESP8266 core. The section sizes of the
  second and third builds were identical. **Decision:** prove "firmware unchanged" with equal section sizes
  plus `git diff` showing no change to `lib/`, `src/`, `include/` or the
  firmware environments; do not compare hashes. Making the build reproducible
  is a possible follow-up.
- **Baseline (native test, 2026-12-12)**: `pio test -e native` gave 17 test
  cases, 17 succeeded (`test_ota_updater` 14, `test_relay_controller` 3).

## R9. Flags confirmed to work through `pio test`

**(trial)** Arguments are passed with `-a`, one flag per `-a`:

- `pio test -e native -a "--gtest_shuffle" -a "--gtest_repeat=10"` passed.
  Putting both flags in one `-a` string passes them as a single argument and
  fails.
- `pio test -e native -f test_ota_updater -a "--gtest_filter=OtaUpdaterTest.*"`
  runs a single suite and test group.
- The environment variables `GTEST_SHUFFLE=1 GTEST_REPEAT=10 pio test -e native`
  work too.

## R10. Pre-existing gap found while planning (not fixed here)

`OtaUpdater::checkForUpdate()` installs whenever the available version
*differs* from the current one (`!=`). An empty, malformed or *older* version
in `version.txt` would therefore start an install. The constitution's
Principle III requires that "unparseable versions [be treated] as invalid,
never as newer". This is a firmware behavior change, so FR-012 keeps it out of
this feature. PR 2 MUST NOT add tests that pin the current `!=` behavior for
such inputs. Follow-up: assess it with `/speckit-bug-assess`.

## R11. Proving tests fail without writing them first (Principle VI)

- **Decision**: Record the test-first exception (the behavior already exists,
  so a new test can't fail before the code is written), and replace it with
  a mutation matrix ([data-model.md](data-model.md), "Mutation matrix").
  Every migrated test and every new row must fail under at least one
  deliberate, temporary defect in the production code it covers. The owner
  chose this over one mutation per behavior group, so that each test has its
  own evidence (spec FR-016, SC-008).
- **Procedure**: copy the production file to `.pio/mutation/` (gitignored),
  apply the defect, run the suite, record the failing tests, copy the file
  back, and confirm with `cmp` that it is byte-identical. Copying back
  restores the CRLF working-tree state exactly. `git checkout` would not, and
  it would also discard other local changes.
- **Finding while designing the matrix**: the original rollover test (O11)
  doesn't catch the classic wrapping-sum defect `now > last + interval`
  (M24). With it, all three of O11's time points still give the expected
  result. PR 2 adds the row `rollover_elapsed_5_not_due` (last check at
  `UINT32_MAX-10`, now `UINT32_MAX-5`), which fails under M24.
- **Alternatives considered**: one mutation per behavior group (fewer runs,
  but no per-test evidence); a mutation-testing tool such as Mull (too heavy
  for 2 suites and 2 production files).
